// SPDX-License-Identifier: GPL-2.0-only
/*
 * 4K user ABI on the 16K kernel, per mm. VMAs and PTEs stay at PAGE_SIZE; the subpages of every PAGE_SIZE page whose
 * 4K layout differs from its VMA are tracked here. Such a page is backed by its VMA with the union of the protections
 * of its mapped subpages. A page shared by different mappings is copied into private anonymous memory.
 */
#include <linux/audit.h>
#include <linux/elf.h>
#include <linux/file.h>
#include <linux/fs.h>
#include <linux/mm.h>
#include <linux/mman.h>
#include <linux/pagemap.h>
#include <linux/security.h>
#include <linux/slab.h>
#include <linux/syscalls.h>
#include <linux/uaccess.h>
#include <linux/userfaultfd_k.h>

#include <asm/host.h>
#include <asm/page_compat.h>
#include <asm/syscall.h>

#define SUB_SHIFT	12
#define SUB_SIZE	(1UL << SUB_SHIFT)
#define SUB_ALIGN(x)	ALIGN(x, SUB_SIZE)
#define SUBS		(PAGE_SIZE >> SUB_SHIFT)

/*
 * A page's subpages are nibbles, subpage i at bit 4 * i: SUB_MAPPED | PROT_READ | PROT_WRITE | PROT_EXEC, zero when
 * unmapped.
 */
#define SUB_MAPPED	8UL
#define SUB_PROT	7UL
#define SUB_ONES	(((1UL << (4 * SUBS)) - 1) / 15)
#define SUB_ALL		(SUB_ONES * 15)

static_assert(4 * SUBS < BITS_PER_LONG);
static_assert(VM_READ == PROT_READ && VM_WRITE == PROT_WRITE && VM_EXEC == PROT_EXEC);

asmlinkage long __arm64_sys_brk(const struct pt_regs *regs);
asmlinkage long __arm64_sys_mprotect(const struct pt_regs *regs);
asmlinkage long __arm64_sys_munmap(const struct pt_regs *regs);
asmlinkage long __arm64_sys_madvise(const struct pt_regs *regs);
asmlinkage long __arm64_sys_mremap(const struct pt_regs *regs);
asmlinkage long __arm64_sys_mincore(const struct pt_regs *regs);
asmlinkage long __arm64_sys_msync(const struct pt_regs *regs);
asmlinkage long __arm64_sys_prctl(const struct pt_regs *regs);

static long call(syscall_fn_t fn, unsigned long a0, unsigned long a1,
		 unsigned long a2, unsigned long a3, unsigned long a4)
{
	struct pt_regs regs = { .regs = { a0, a1, a2, a3, a4 } };

	return fn(&regs);
}

static struct swipterm_page_compat *page_compat_alloc(void)
{
	struct swipterm_page_compat *pc = kmalloc(sizeof(*pc), GFP_KERNEL);

	if (!pc)
		return NULL;
	mutex_init(&pc->lock);
	pc->owner = NULL;
	xa_init(&pc->pages);
	return pc;
}

/*
 * MDWE applies to the 4K requests, the PAGE_SIZE operations that emulate them run exempt under the lock: a page
 * holding writable and executable subpages is necessarily writable and executable.
 */
static void page_compat_lock(struct swipterm_page_compat *pc)
{
	mutex_lock(&pc->lock);
	pc->owner = current;
}

static void page_compat_unlock(struct swipterm_page_compat *pc)
{
	pc->owner = NULL;
	mutex_unlock(&pc->lock);
}

bool swipterm_page_compat_mdwe_exempt(void)
{
	struct swipterm_page_compat *pc = current->mm->context.page_compat;

	return pc && READ_ONCE(pc->owner) == current;
}

int swipterm_page_compat_dup(struct mm_struct *oldmm, struct mm_struct *mm)
{
	struct swipterm_page_compat *pc = page_compat_alloc();
	unsigned long index;
	void *entry;
	int err;

	if (!pc)
		return -ENOMEM;
	mm->context.page_compat = pc;
	xa_for_each(&oldmm->context.page_compat->pages, index, entry) {
		if (!vma_lookup(mm, index << PAGE_SHIFT))
			continue;
		err = xa_err(xa_store(&pc->pages, index, entry, GFP_KERNEL));
		if (err)
			return err;
	}
	return 0;
}

void swipterm_page_compat_free(struct mm_struct *mm)
{
	struct swipterm_page_compat *pc = mm->context.page_compat;

	mm->context.page_compat = NULL;
	xa_destroy(&pc->pages);
	mutex_destroy(&pc->lock);
	kfree(pc);
}

static unsigned long user_prot(unsigned long prot)
{
	prot &= SUB_PROT;
	if ((prot & PROT_READ) && (current->personality & READ_IMPLIES_EXEC))
		prot |= PROT_EXEC;
	return prot;
}

static bool mdwe_denies_map(unsigned long prot)
{
	return test_bit(MMF_HAS_MDWE, &current->mm->flags) &&
	       (prot & PROT_WRITE) && (prot & PROT_EXEC);
}

static unsigned long subs_of(unsigned long prot)
{
	return SUB_ONES * (SUB_MAPPED | prot);
}

static unsigned long subs_prot(unsigned long subs)
{
	unsigned long prot = 0;

	for (; subs; subs >>= 4)
		prot |= subs & SUB_PROT;
	return prot;
}

/* The nibbles of the subpages of @page inside [start, end). */
static unsigned long cover(unsigned long page, unsigned long start,
			   unsigned long end)
{
	unsigned long subs = 0;
	unsigned int i;

	for (i = 0; i < SUBS; i++) {
		unsigned long addr = page + i * SUB_SIZE;

		if (addr >= start && addr < end)
			subs |= 15UL << (4 * i);
	}
	return subs;
}

/* The nibbles of the mapped subpages in @subs. */
static unsigned long mapped(unsigned long subs)
{
	return ((subs >> 3) & SUB_ONES) * 15;
}

/* Called with mmap_lock held. */
static unsigned long page_subs(struct mm_struct *mm,
			       struct swipterm_page_compat *pc,
			       unsigned long page)
{
	struct vm_area_struct *vma = vma_lookup(mm, page);
	void *entry;

	if (!vma)
		return 0;
	entry = xa_load(&pc->pages, page >> PAGE_SHIFT);
	if (entry)
		return xa_to_value(entry);
	return subs_of(vma->vm_flags & SUB_PROT);
}

static int page_subs_locked(struct mm_struct *mm,
			    struct swipterm_page_compat *pc,
			    unsigned long first, unsigned long *first_subs,
			    unsigned long last, unsigned long *last_subs)
{
	if (mmap_read_lock_killable(mm))
		return -EINTR;
	*first_subs = page_subs(mm, pc, first);
	*last_subs = page_subs(mm, pc, last);
	mmap_read_unlock(mm);
	return 0;
}

static int store_subs(struct swipterm_page_compat *pc, unsigned long page,
		      unsigned long subs)
{
	unsigned long index = page >> PAGE_SHIFT;

	if (!subs || ((subs & SUB_MAPPED) && subs == SUB_ONES * (subs & 15))) {
		xa_erase(&pc->pages, index);
		return 0;
	}
	return xa_err(xa_store(&pc->pages, index, xa_mk_value(subs),
			       GFP_KERNEL));
}

static void drop_range(struct swipterm_page_compat *pc, unsigned long start,
		       unsigned long end)
{
	unsigned long index;
	void *entry;

	if (start >= end)
		return;
	xa_for_each_range(&pc->pages, index, entry, start >> PAGE_SHIFT,
			  (end >> PAGE_SHIFT) - 1)
		xa_erase(&pc->pages, index);
}

static long protect(unsigned long start, unsigned long end, unsigned long prot)
{
	return call(__arm64_sys_mprotect, start, end - start, prot, 0, 0);
}

/* The host keeps EL0 code per physical page; kernel stores through the linear map bypass it. */
static void flush_icache(struct mm_struct *mm, unsigned long start,
			 unsigned long end)
{
	struct page *page;

	mmap_read_lock(mm);
	for (; start < end; start += PAGE_SIZE) {
		if (get_user_pages_remote(mm, start, 1,
					  FOLL_FORCE | FOLL_NOFAULT, &page,
					  NULL) != 1)
			continue;
		swipterm_host_icache_flush(page_to_phys(page), PAGE_SIZE);
		put_page(page);
	}
	mmap_read_unlock(mm);
}

static void clear_subs(struct mm_struct *mm, unsigned long page,
		       unsigned long subs)
{
	unsigned int i;

	for (i = 0; i < SUBS; i++) {
		if ((subs >> (4 * i)) & SUB_MAPPED)
			access_remote_vm(mm, page + i * SUB_SIZE,
					 page_address(ZERO_PAGE(0)), SUB_SIZE,
					 FOLL_WRITE | FOLL_FORCE);
	}
}

/* Zeroes the @subs subpages of an anonymous @page, file pages keep their contents. */
static void zero_subs(struct mm_struct *mm, unsigned long page,
		      unsigned long subs)
{
	struct vm_area_struct *vma;
	bool anonymous;

	mmap_read_lock(mm);
	vma = vma_lookup(mm, page);
	anonymous = vma && vma_is_anonymous(vma);
	mmap_read_unlock(mm);
	if (anonymous)
		clear_subs(mm, page, subs);
}

static int check_file_copy(struct file *file, unsigned long prot,
			   unsigned long flags)
{
	if (!(file->f_mode & FMODE_READ))
		return -EACCES;
	if ((prot & PROT_EXEC) && path_noexec(&file->f_path))
		return -EPERM;
	return security_mmap_file(file, prot, flags);
}

/* Replaces [first, last) with private anonymous memory holding [start, end) read from @file at @off. */
static int map_copy(unsigned long first, unsigned long last,
		    unsigned long start, unsigned long end, unsigned long prot,
		    struct file *file, unsigned long off)
{
	unsigned long page, ret;
	void *buf;
	int err = 0;

	buf = kmalloc(PAGE_SIZE, GFP_KERNEL);
	if (!buf)
		return -ENOMEM;
	ret = vm_mmap(NULL, first, last - first, PROT_READ | PROT_WRITE,
		      MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, 0);
	if (IS_ERR_VALUE(ret))
		err = ret;
	for (page = first; page < last && !err; page += PAGE_SIZE) {
		unsigned long from = max(page, start);
		unsigned long to = min(page + PAGE_SIZE, end);
		loff_t pos = off + (from - start);
		ssize_t n;

		memset(buf, 0, PAGE_SIZE);
		n = kernel_read(file, buf + (from - page), to - from, &pos);
		if (n < 0)
			err = n;
		else if (copy_to_user((void __user *)page, buf, PAGE_SIZE))
			err = -EFAULT;
	}
	if (!err && prot != (PROT_READ | PROT_WRITE))
		err = protect(first, last, prot);
	if (!err && (prot & PROT_EXEC))
		flush_icache(current->mm, first, last);
	kfree(buf);
	return err;
}

/*
 * Replaces @page, which holds the @keep subpages of other mappings, with private anonymous memory holding them and
 * [start, end) read from @file at @off or zero. The old page is unmapped and the new one filled under the mmap_lock,
 * so faults on the page wait for it instead of seeing it half built.
 */
static int merge_page(unsigned long page, unsigned long keep,
		      unsigned long start, unsigned long end, unsigned long prot,
		      struct file *file, unsigned long off)
{
	const unsigned long flags = MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED;
	struct mm_struct *mm = current->mm;
	unsigned long from = max(page, start), to = min(page + PAGE_SIZE, end);
	unsigned long populate, ret;
	struct page *old = NULL, *new;
	struct vm_area_struct *vma;
	unsigned int i;
	LIST_HEAD(uf);
	void *buf;
	int err;

	prot |= subs_prot(keep);
	buf = kzalloc(PAGE_SIZE, GFP_KERNEL);
	if (!buf)
		return -ENOMEM;
	if (file && from < to) {
		loff_t pos = off + (from - start);
		ssize_t n = kernel_read(file, buf + (from - page), to - from,
					&pos);

		if (n < 0) {
			err = n;
			goto out;
		}
	}
	err = security_mmap_file(NULL, prot, flags);
	if (err)
		goto out;

	if (mmap_write_lock_killable(mm)) {
		err = -EINTR;
		goto out;
	}
	vma = vma_lookup(mm, page);
	if (vma) {
		vma_start_write(vma);
		if (get_user_pages_remote(mm, page, 1, FOLL_FORCE, &old,
					  NULL) != 1)
			old = NULL;
	}
	ret = do_mmap(NULL, page, PAGE_SIZE, prot, flags, 0, 0, &populate, &uf);
	if (IS_ERR_VALUE(ret)) {
		err = ret;
		goto unlock;
	}
	if (get_user_pages_remote(mm, page, 1, FOLL_WRITE | FOLL_FORCE, &new,
				  NULL) != 1) {
		err = -EFAULT;
		goto unlock;
	}
	for (i = 0; old && i < SUBS; i++) {
		unsigned long offset = i * SUB_SIZE;

		if ((keep >> (4 * i)) & SUB_MAPPED)
			memcpy(buf + offset, page_address(old) + offset,
			       SUB_SIZE);
	}
	memcpy(page_address(new), buf, PAGE_SIZE);
	if (prot & PROT_EXEC)
		swipterm_host_icache_flush(page_to_phys(new), PAGE_SIZE);
	put_page(new);
unlock:
	mmap_write_unlock(mm);
	userfaultfd_unmap_complete(mm, &uf);
	if (old)
		put_page(old);
out:
	kfree(buf);
	return err;
}

/* Records [start, end) as mapped with @prot next to the surviving @keep_first and @keep_last subpages. */
static int commit_map(struct swipterm_page_compat *pc, unsigned long start,
		      unsigned long end, unsigned long prot,
		      unsigned long keep_first, unsigned long keep_last)
{
	unsigned long first = start & PAGE_MASK, last = PAGE_ALIGN(end);
	unsigned long tail = last - PAGE_SIZE;
	int err;

	drop_range(pc, first, last);
	err = store_subs(pc, first, keep_first |
			 (cover(first, start, end) & subs_of(prot)));
	if (!err && tail != first)
		err = store_subs(pc, tail, keep_last |
				 (cover(tail, start, end) & subs_of(prot)));
	return err;
}

/* Called with mmap_lock held. The mapping on both sides uses the same page cache page. */
static bool same_shared_page(struct mm_struct *mm, struct file *file,
			     unsigned long page, unsigned long off)
{
	struct vm_area_struct *vma = vma_lookup(mm, page);

	return vma && (vma->vm_flags & VM_SHARED) && vma->vm_file &&
	       vma->vm_file->f_mapping == file->f_mapping &&
	       linear_page_index(vma, page) == off >> PAGE_SHIFT;
}

static int map_edge(unsigned long page, unsigned long keep, bool shared,
		    unsigned long addr, unsigned long end, unsigned long prot,
		    unsigned long flags, struct file *file, unsigned long off)
{
	unsigned long ret;

	if (!shared)
		return merge_page(page, keep, addr, end, prot, file, off);

	ret = vm_mmap(file, page, PAGE_SIZE, prot | subs_prot(keep), flags,
		      off + page - addr);
	return IS_ERR_VALUE(ret) ? ret : 0;
}

static unsigned long map_fixed(struct swipterm_page_compat *pc,
			       struct file *file, unsigned long addr,
			       unsigned long len, unsigned long prot,
			       unsigned long flags, unsigned long off)
{
	struct mm_struct *mm = current->mm;
	unsigned long end = addr + len, first = addr & PAGE_MASK;
	unsigned long last = PAGE_ALIGN(end), tail = last - PAGE_SIZE;
	unsigned long first_cover = cover(first, addr, end);
	unsigned long tail_cover = cover(tail, addr, end);
	unsigned long keep_first, keep_last, from, to, ret;
	bool direct = !file || !((addr - off) & ~PAGE_MASK);
	bool share_first = false, share_last = false;
	int err;

	if (mmap_read_lock_killable(mm))
		return -EINTR;
	keep_first = page_subs(mm, pc, first);
	keep_last = page_subs(mm, pc, tail);
	if ((flags & MAP_FIXED_NOREPLACE) &&
	    ((keep_first & first_cover) || (keep_last & tail_cover) ||
	     (first + PAGE_SIZE < tail &&
	      find_vma_intersection(mm, first + PAGE_SIZE, tail)))) {
		mmap_read_unlock(mm);
		return -EEXIST;
	}
	keep_first &= ~first_cover;
	keep_last &= ~tail_cover;
	if (tail == first) {
		keep_first |= keep_last;
		keep_last = 0;
	}
	if (file && direct && (flags & MAP_TYPE) != MAP_PRIVATE) {
		if (keep_first)
			share_first = same_shared_page(mm, file, first, off + first - addr);
		if (keep_last)
			share_last = same_shared_page(mm, file, tail, off + tail - addr);
	}
	mmap_read_unlock(mm);
	flags = (flags & ~MAP_FIXED_NOREPLACE) | MAP_FIXED;

	/* Copies, including the private pages rebuilt around kept subpages, cannot share writes. */
	if ((flags & MAP_TYPE) != MAP_PRIVATE && (prot & PROT_WRITE) &&
	    ((keep_first && !share_first) || (keep_last && !share_last) || !direct))
		return -EINVAL;
	if (file && (!direct || (keep_first && !share_first) || (keep_last && !share_last))) {
		err = check_file_copy(file, prot, flags);
		if (err)
			return err;
	}

	from = keep_first ? first + PAGE_SIZE : first;
	to = keep_last ? tail : last;
	err = 0;
	if (from < to && direct) {
		ret = vm_mmap(file, from, to - from, prot, flags,
			      file ? off + from - addr : 0);
		if (IS_ERR_VALUE(ret))
			return ret;
	} else if (from < to) {
		err = map_copy(from, to, addr, end, user_prot(prot), file, off);
	}
	if (!err && keep_first)
		err = map_edge(first, keep_first, share_first, addr, end,
			       user_prot(prot), flags, file, off);
	if (!err && keep_last)
		err = map_edge(tail, keep_last, share_last, addr, end,
			       user_prot(prot), flags, file, off);
	if (!err)
		err = commit_map(pc, addr, end, user_prot(prot), keep_first,
				 keep_last);
	return err ?: addr;
}

static unsigned long compat_mmap(struct swipterm_page_compat *pc,
				 struct file *file, unsigned long addr,
				 unsigned long len, unsigned long prot,
				 unsigned long flags, unsigned long off)
{
	unsigned long head, base;
	int err;

	if (!len)
		return -EINVAL;
	len = SUB_ALIGN(len);
	if (!len || len > TASK_SIZE)
		return -ENOMEM;
	if (!file)
		off = 0;
	if (off & (SUB_SIZE - 1))
		return -EINVAL;
	if (off + len < off)
		return -EOVERFLOW;

	if (flags & (MAP_FIXED | MAP_FIXED_NOREPLACE)) {
		if (addr & (SUB_SIZE - 1))
			return -EINVAL;
		if (addr > TASK_SIZE - len)
			return -ENOMEM;
		return map_fixed(pc, file, addr, len, prot, flags, off);
	}

	/* Place the mapping congruent to the file so it maps the page cache directly. */
	head = off & ~PAGE_MASK;
	base = vm_mmap(file, addr & PAGE_MASK, PAGE_ALIGN(head + len), prot,
		       flags, off - head);
	if (IS_ERR_VALUE(base))
		return base;
	err = commit_map(pc, base + head, base + head + len, user_prot(prot),
			 0, 0);
	return err ?: base + head;
}

static long compat_munmap(struct swipterm_page_compat *pc, unsigned long addr,
			  unsigned long len)
{
	struct mm_struct *mm = current->mm;
	unsigned long end, first, last, tail, first_subs, tail_subs;
	unsigned long left_first, left_last, from, to;
	long err;

	len = SUB_ALIGN(len);
	if ((addr & (SUB_SIZE - 1)) || !len || len > TASK_SIZE ||
	    addr > TASK_SIZE - len)
		return -EINVAL;
	end = addr + len;
	first = addr & PAGE_MASK;
	last = PAGE_ALIGN(end);
	tail = last - PAGE_SIZE;

	err = page_subs_locked(mm, pc, first, &first_subs, tail, &tail_subs);
	if (err)
		return err;
	left_first = first_subs & ~cover(first, addr, end);
	left_last = tail_subs & ~cover(tail, addr, end);

	from = left_first ? first + PAGE_SIZE : first;
	to = left_last ? tail : last;
	if (from < to) {
		err = vm_munmap(from, to - from);
		if (err)
			return err;
		drop_range(pc, from, to);
	}
	if (left_first) {
		if (subs_prot(left_first) != subs_prot(first_subs))
			protect(first, first + PAGE_SIZE, subs_prot(left_first));
		err = store_subs(pc, first, left_first);
	}
	if (!err && left_last && tail != first) {
		if (subs_prot(left_last) != subs_prot(tail_subs))
			protect(tail, last, subs_prot(left_last));
		err = store_subs(pc, tail, left_last);
	}
	return err;
}

static long reprotect(struct swipterm_page_compat *pc, unsigned long page,
		      unsigned long subs, unsigned long covered,
		      unsigned long prot)
{
	unsigned long next = (subs & ~covered) | (covered & subs_of(prot));
	long err = 0;

	if (subs_prot(next) != subs_prot(subs))
		err = protect(page, page + PAGE_SIZE, subs_prot(next));
	if (err)
		return err;
	if (prot & PROT_EXEC)
		flush_icache(current->mm, page, page + PAGE_SIZE);
	return store_subs(pc, page, next);
}

/* Called with mmap_lock held. Whether a mapped subpage of [start, end) is not executable. */
static bool gains_exec(struct mm_struct *mm, struct swipterm_page_compat *pc,
		       unsigned long start, unsigned long end)
{
	VMA_ITERATOR(vmi, mm, start);
	struct vm_area_struct *vma;
	unsigned long index, subs;
	void *entry;

	for_each_vma_range(vmi, vma, end) {
		if (!(vma->vm_flags & VM_EXEC))
			return true;
	}
	xa_for_each_range(&pc->pages, index, entry, start >> PAGE_SHIFT,
			  (end - 1) >> PAGE_SHIFT) {
		subs = xa_to_value(entry) & cover(index << PAGE_SHIFT, start, end);
		if ((subs >> 3) & ~(subs >> 2) & SUB_ONES)
			return true;
	}
	return false;
}

static long mdwe_check_protect(struct swipterm_page_compat *pc,
			       unsigned long addr, unsigned long len,
			       unsigned long prot)
{
	struct mm_struct *mm = current->mm;
	unsigned long end = SUB_ALIGN(addr + len);
	bool denied;

	prot = user_prot(prot);
	if (!test_bit(MMF_HAS_MDWE, &mm->flags) || !(prot & PROT_EXEC) ||
	    (addr & (SUB_SIZE - 1)) || end <= addr)
		return 0;
	if (prot & PROT_WRITE)
		return -EACCES;
	if (mmap_read_lock_killable(mm))
		return -EINTR;
	denied = gains_exec(mm, pc, addr, end);
	mmap_read_unlock(mm);
	return denied ? -EACCES : 0;
}

static long compat_mprotect(struct swipterm_page_compat *pc,
			    unsigned long addr, unsigned long len,
			    unsigned long prot)
{
	struct mm_struct *mm = current->mm;
	unsigned long end, first, last, tail, first_cover, tail_cover;
	unsigned long first_subs, tail_subs, from, to, index;
	void *entry;
	long err = 0;

	if (addr & (SUB_SIZE - 1))
		return -EINVAL;
	if (!len)
		return 0;
	end = SUB_ALIGN(addr + len);
	if (end <= addr)
		return -ENOMEM;
	first = addr & PAGE_MASK;
	last = PAGE_ALIGN(end);
	if (prot & (PROT_GROWSDOWN | PROT_GROWSUP))
		return call(__arm64_sys_mprotect, first, last - first, prot, 0,
			    0);
	tail = last - PAGE_SIZE;
	first_cover = cover(first, addr, end);
	tail_cover = cover(tail, addr, end);
	from = first_cover == SUB_ALL ? first : first + PAGE_SIZE;
	to = tail_cover == SUB_ALL ? last : tail;

	if (mmap_read_lock_killable(mm))
		return -EINTR;
	first_subs = page_subs(mm, pc, first);
	tail_subs = page_subs(mm, pc, tail);
	if (mapped(first_subs & first_cover) != first_cover ||
	    mapped(tail_subs & tail_cover) != tail_cover)
		err = -ENOMEM;
	if (!err && from < to) {
		xa_for_each_range(&pc->pages, index, entry, from >> PAGE_SHIFT,
				  (to >> PAGE_SHIFT) - 1) {
			if (mapped(xa_to_value(entry)) != SUB_ALL) {
				err = -ENOMEM;
				break;
			}
		}
	}
	mmap_read_unlock(mm);
	if (err)
		return err;

	if (from < to) {
		err = call(__arm64_sys_mprotect, from, to - from, prot, 0, 0);
		if (err)
			return err;
		drop_range(pc, from, to);
	}
	prot = user_prot(prot);
	if (first < from)
		err = reprotect(pc, first, first_subs, first_cover, prot);
	if (!err && to < last && tail != first)
		err = reprotect(pc, tail, tail_subs, tail_cover, prot);
	return err;
}

static long compat_madvise(struct swipterm_page_compat *pc,
			   unsigned long addr, unsigned long len_in,
			   int behavior)
{
	struct mm_struct *mm = current->mm;
	unsigned long end, len, first, last, tail, first_subs, tail_subs;
	unsigned long first_cover, tail_cover, from, to;
	long err;

	if (addr & (SUB_SIZE - 1))
		return -EINVAL;
	len = SUB_ALIGN(len_in);
	if (len_in && !len)
		return -EINVAL;
	end = addr + len;
	if (end < addr)
		return -EINVAL;
	if (end == addr)
		return 0;
	first = addr & PAGE_MASK;
	last = PAGE_ALIGN(end);

	switch (behavior) {
	case MADV_DONTNEED:
	case MADV_DONTNEED_LOCKED:
	case MADV_FREE:
	case MADV_REMOVE:
	case MADV_DONTFORK:
	case MADV_DOFORK:
	case MADV_WIPEONFORK:
	case MADV_KEEPONFORK:
		break;
	default:
		return do_madvise(mm, first, last - first, behavior);
	}

	/* Pages holding subpages of other mappings stay out of the range. */
	tail = last - PAGE_SIZE;
	first_cover = cover(first, addr, end);
	tail_cover = cover(tail, addr, end);
	err = page_subs_locked(mm, pc, first, &first_subs, tail, &tail_subs);
	if (err)
		return err;
	from = first_subs & ~first_cover ? first + PAGE_SIZE : first;
	to = tail_subs & ~tail_cover ? tail : last;
	if (from < to) {
		err = do_madvise(mm, from, to - from, behavior);
		if (err)
			return err;
	}
	if (behavior == MADV_DONTNEED || behavior == MADV_DONTNEED_LOCKED) {
		if (first < from)
			zero_subs(mm, first, first_subs & first_cover);
		if (to < last && tail != first)
			zero_subs(mm, tail, tail_subs & tail_cover);
	}
	return 0;
}

static long compat_mincore(struct swipterm_page_compat *pc, unsigned long addr,
			   unsigned long len, unsigned char __user *vec)
{
	unsigned char pages[64], subs[64 * SUBS];
	unsigned long end, first, last, page, next, index;
	unsigned int count, n;
	void *entry;
	long err;

	if (addr & (SUB_SIZE - 1))
		return -EINVAL;
	if (len > TASK_SIZE || addr > TASK_SIZE - len)
		return -ENOMEM;
	end = SUB_ALIGN(addr + len);
	if (!access_ok(vec, (end - addr) >> SUB_SHIFT))
		return -EFAULT;

	/* Each page yields at least one subpage byte, vec holds the page bytes before they are expanded. */
	for (; addr < end; addr = next, vec += count) {
		first = addr & PAGE_MASK;
		last = min(PAGE_ALIGN(end), first + ARRAY_SIZE(pages) * PAGE_SIZE);
		next = min(end, last);
		n = (last - first) >> PAGE_SHIFT;
		err = call(__arm64_sys_mincore, first, last - first,
			   (unsigned long)vec, 0, 0);
		if (err)
			return err;
		if (copy_from_user(pages, vec, n))
			return -EFAULT;
		xa_for_each_range(&pc->pages, index, entry, first >> PAGE_SHIFT,
				  (last >> PAGE_SHIFT) - 1) {
			unsigned long covered = cover(index << PAGE_SHIFT, addr,
						      next);

			if ((mapped(xa_to_value(entry)) & covered) != covered)
				return -ENOMEM;
		}
		for (count = 0, page = addr; page < next; page += SUB_SIZE)
			subs[count++] = pages[(page - first) >> PAGE_SHIFT];
		if (copy_to_user(vec, subs, count))
			return -EFAULT;
	}
	return 0;
}

/* Gives @page the subpages of [start, end), subpages new to the range take the VMA protection. */
static int resize_page(struct swipterm_page_compat *pc, unsigned long page,
		       unsigned long start, unsigned long end)
{
	struct mm_struct *mm = current->mm;
	unsigned long subs, vm_prot, covered, fresh, result;
	struct vm_area_struct *vma;
	bool anonymous;

	mmap_read_lock(mm);
	vma = vma_lookup(mm, page);
	subs = page_subs(mm, pc, page);
	vm_prot = vma ? vma->vm_flags & SUB_PROT : 0;
	anonymous = vma && vma_is_anonymous(vma);
	mmap_read_unlock(mm);
	if (!vma)
		return 0;

	covered = cover(page, start, end);
	fresh = covered & ~mapped(subs);
	result = (subs & covered) | (fresh & subs_of(vm_prot));
	if (anonymous)
		clear_subs(mm, page, fresh);
	if (subs_prot(result) != vm_prot)
		protect(page, page + PAGE_SIZE, subs_prot(result));
	return store_subs(pc, page, result);
}

/* The old range is page aligned and owns its last page, so the generic mremap moves it whole. */
static unsigned long mremap_pages(struct swipterm_page_compat *pc,
				  unsigned long addr, unsigned long old_len,
				  unsigned long new_len, unsigned long flags,
				  unsigned long new_addr)
{
	unsigned long old_pages = PAGE_ALIGN(old_len);
	unsigned long new_pages = PAGE_ALIGN(new_len);
	unsigned long ret, index, old_tail, new_tail;
	void *entry;
	int err;

	ret = call(__arm64_sys_mremap, addr, old_pages, new_pages, flags,
		   new_addr);
	if (IS_ERR_VALUE(ret))
		return ret;
	if (ret != addr) {
		drop_range(pc, ret, ret + new_pages);
		xa_for_each_range(&pc->pages, index, entry, addr >> PAGE_SHIFT,
				  (addr + min(old_pages, new_pages) - 1) >>
				  PAGE_SHIFT) {
			err = xa_err(xa_store(&pc->pages,
					      index - (addr >> PAGE_SHIFT) +
					      (ret >> PAGE_SHIFT),
					      entry, GFP_KERNEL));
			if (err)
				return err;
		}
		if (!(flags & MREMAP_DONTUNMAP))
			drop_range(pc, addr, addr + old_pages);
	} else {
		drop_range(pc, addr + new_pages, addr + old_pages);
	}

	old_tail = ret + min(old_pages, new_pages) - PAGE_SIZE;
	new_tail = ret + new_pages - PAGE_SIZE;
	err = resize_page(pc, old_tail, ret, ret + new_len);
	if (!err && new_tail != old_tail)
		err = resize_page(pc, new_tail, ret, ret + new_len);
	return err ?: ret;
}

static unsigned long range_used(struct mm_struct *mm,
				struct swipterm_page_compat *pc,
				unsigned long start, unsigned long end)
{
	unsigned long page, used = 0;

	mmap_read_lock(mm);
	for (page = start & PAGE_MASK; page < end && !used; page += PAGE_SIZE)
		used = page_subs(mm, pc, page) & cover(page, start, end);
	mmap_read_unlock(mm);
	return used;
}

static unsigned long sub_prot_at(struct mm_struct *mm,
				 struct swipterm_page_compat *pc,
				 unsigned long addr)
{
	unsigned long subs = page_subs(mm, pc, addr & PAGE_MASK);

	return (subs >> (4 * ((addr & ~PAGE_MASK) >> SUB_SHIFT))) & SUB_PROT;
}

/* Copies the contents and subpage protections of [from, from + len) to the read-write mapping at @to. */
static long copy_range(struct swipterm_page_compat *pc, unsigned long from,
		       unsigned long to, unsigned long len)
{
	struct mm_struct *mm = current->mm;
	unsigned long done, run, prot;
	void *buf;
	long err = 0;

	buf = kmalloc(PAGE_SIZE, GFP_KERNEL);
	if (!buf)
		return -ENOMEM;
	for (done = 0; done < len && !err; done += run) {
		run = min(len - done, PAGE_SIZE);
		if (access_remote_vm(mm, from + done, buf, run, FOLL_FORCE) !=
		    run)
			err = -EFAULT;
		else if (copy_to_user((void __user *)(to + done), buf, run))
			err = -EFAULT;
	}
	kfree(buf);

	for (done = 0; done < len && !err; done += run) {
		mmap_read_lock(mm);
		prot = sub_prot_at(mm, pc, from + done);
		for (run = SUB_SIZE; done + run < len &&
		     sub_prot_at(mm, pc, from + done + run) == prot;
		     run += SUB_SIZE)
			;
		mmap_read_unlock(mm);
		if (prot != (PROT_READ | PROT_WRITE))
			err = compat_mprotect(pc, to + done, run, prot);
	}
	return err;
}

/* The old range shares a page with other mappings: emulate on top of the 4K mmap and munmap. */
static unsigned long mremap_subs(struct swipterm_page_compat *pc,
				 unsigned long addr, unsigned long old_len,
				 unsigned long new_len, unsigned long flags,
				 unsigned long new_addr)
{
	struct mm_struct *mm = current->mm;
	unsigned long old_end = addr + old_len, ret, prot, map_flags, off = 0;
	struct vm_area_struct *vma;
	struct file *file = NULL;
	bool shared;
	long err;

	if (new_len <= old_len && !(flags & MREMAP_FIXED)) {
		err = new_len < old_len ?
		      compat_munmap(pc, addr + new_len, old_len - new_len) : 0;
		return err ?: addr;
	}

	if (mmap_read_lock_killable(mm))
		return -EINTR;
	vma = vma_lookup(mm, addr);
	if (!vma || !(page_subs(mm, pc, addr & PAGE_MASK) & subs_of(0) &
		      cover(addr & PAGE_MASK, addr, addr + SUB_SIZE))) {
		mmap_read_unlock(mm);
		return -EFAULT;
	}
	shared = vma->vm_flags & VM_SHARED;
	if (vma->vm_file) {
		file = get_file(vma->vm_file);
		off = (vma->vm_pgoff << PAGE_SHIFT) + addr - vma->vm_start;
	}
	prot = sub_prot_at(mm, pc, old_end - SUB_SIZE);
	mmap_read_unlock(mm);
	map_flags = (shared ? MAP_SHARED : MAP_PRIVATE) |
		    (file ? 0 : MAP_ANONYMOUS);

	if (!(flags & MREMAP_MAYMOVE)) {
		ret = -ENOMEM;
		if (!range_used(mm, pc, old_end, addr + new_len))
			ret = map_fixed(pc, file, old_end, new_len - old_len,
					prot, map_flags | MAP_FIXED,
					off + old_len);
		if (!IS_ERR_VALUE(ret))
			ret = addr;
		goto out;
	}

	/* Shared mappings map the same object again, private ones are copied. */
	map_flags |= flags & MREMAP_FIXED ? MAP_FIXED : 0;
	if (shared)
		ret = compat_mmap(pc, file, new_addr, new_len, prot, map_flags,
				  off);
	else
		ret = compat_mmap(pc, NULL, new_addr, new_len,
				  PROT_READ | PROT_WRITE,
				  (map_flags & ~MAP_TYPE) | MAP_PRIVATE |
				  MAP_ANONYMOUS, 0);
	if (IS_ERR_VALUE(ret))
		goto out;
	if (!shared) {
		err = copy_range(pc, addr, ret, min(old_len, new_len));
		if (!err && new_len > old_len && prot != (PROT_READ | PROT_WRITE))
			err = compat_mprotect(pc, ret + old_len,
					      new_len - old_len, prot);
		if (err) {
			compat_munmap(pc, ret, new_len);
			ret = err;
			goto out;
		}
	}
	if (!(flags & MREMAP_DONTUNMAP))
		compat_munmap(pc, addr, old_len);
out:
	if (file)
		fput(file);
	return ret;
}

static unsigned long compat_mremap(struct swipterm_page_compat *pc,
				   unsigned long addr, unsigned long old_len,
				   unsigned long new_len, unsigned long flags,
				   unsigned long new_addr)
{
	struct mm_struct *mm = current->mm;
	unsigned long old_end, tail, new_end;
	bool whole;

	if (flags & ~(MREMAP_FIXED | MREMAP_MAYMOVE | MREMAP_DONTUNMAP))
		return -EINVAL;
	if ((flags & MREMAP_FIXED) && !(flags & MREMAP_MAYMOVE))
		return -EINVAL;
	if ((addr | (flags & MREMAP_FIXED ? new_addr : 0)) & (SUB_SIZE - 1))
		return -EINVAL;
	old_len = SUB_ALIGN(old_len);
	new_len = SUB_ALIGN(new_len);
	if (!old_len || !new_len || old_len > TASK_SIZE || new_len > TASK_SIZE ||
	    addr > TASK_SIZE - old_len)
		return -EINVAL;
	if ((flags & MREMAP_FIXED) && new_addr > TASK_SIZE - new_len)
		return -EINVAL;

	old_end = addr + old_len;
	tail = PAGE_ALIGN(old_end) - PAGE_SIZE;
	if (mmap_read_lock_killable(mm))
		return -EINTR;
	whole = !(addr & ~PAGE_MASK) &&
		!(page_subs(mm, pc, tail) & ~cover(tail, addr, old_end));
	if (whole && (flags & MREMAP_FIXED)) {
		new_end = new_addr + new_len;
		tail = PAGE_ALIGN(new_end) - PAGE_SIZE;
		whole = !(new_addr & ~PAGE_MASK) &&
			!(page_subs(mm, pc, tail) & ~cover(tail, new_addr, new_end));
	}
	mmap_read_unlock(mm);
	if (whole)
		return mremap_pages(pc, addr, old_len, new_len, flags, new_addr);
	return mremap_subs(pc, addr, old_len, new_len, flags, new_addr);
}

long swipterm_page_compat_mmap(struct swipterm_page_compat *pc,
			       unsigned long addr, unsigned long len,
			       unsigned long prot, unsigned long flags,
			       unsigned long fd, unsigned long off)
{
	struct file *file = NULL;
	long ret;

	if (off & (SUB_SIZE - 1))
		return -EINVAL;
	if (!(flags & MAP_ANONYMOUS)) {
		audit_mmap_fd(fd, flags);
		file = fget(fd);
		if (!file)
			return -EBADF;
	} else if (flags & MAP_HUGETLB) {
		return -EINVAL;
	}
	flags &= ~(MAP_EXECUTABLE | MAP_DENYWRITE);

	if (mdwe_denies_map(user_prot(prot))) {
		ret = -EACCES;
	} else {
		page_compat_lock(pc);
		ret = compat_mmap(pc, file, addr, len, prot, flags, off);
		page_compat_unlock(pc);
	}
	if (file)
		fput(file);
	return ret;
}

asmlinkage long __arm64_sys_swipterm_brk(const struct pt_regs *regs)
{
	struct mm_struct *mm = current->mm;
	struct swipterm_page_compat *pc = mm->context.page_compat;
	unsigned long brk = regs->regs[0], old, start, end;
	long ret;

	if (likely(!pc))
		return __arm64_sys_brk(regs);
	page_compat_lock(pc);
	old = READ_ONCE(mm->brk);
	ret = __arm64_sys_brk(regs);
	if (ret == brk && brk < old) {
		start = SUB_ALIGN(brk);
		end = min(PAGE_ALIGN(brk), SUB_ALIGN(old));
		if (start < end)
			zero_subs(mm, brk & PAGE_MASK,
				  cover(brk & PAGE_MASK, start, end));
		drop_range(pc, PAGE_ALIGN(brk), PAGE_ALIGN(old));
	}
	page_compat_unlock(pc);
	return ret;
}

asmlinkage long __arm64_sys_swipterm_munmap(const struct pt_regs *regs)
{
	struct swipterm_page_compat *pc = current->mm->context.page_compat;
	unsigned long addr = untagged_addr(regs->regs[0]);
	long ret;

	if (likely(!pc))
		return __arm64_sys_munmap(regs);
	page_compat_lock(pc);
	ret = compat_munmap(pc, addr, regs->regs[1]);
	page_compat_unlock(pc);
	return ret;
}

asmlinkage long __arm64_sys_swipterm_mprotect(const struct pt_regs *regs)
{
	struct swipterm_page_compat *pc = current->mm->context.page_compat;
	unsigned long addr = untagged_addr(regs->regs[0]);
	long ret;

	if (likely(!pc))
		return __arm64_sys_mprotect(regs);
	page_compat_lock(pc);
	ret = mdwe_check_protect(pc, addr, regs->regs[1], regs->regs[2]);
	if (!ret)
		ret = compat_mprotect(pc, addr, regs->regs[1], regs->regs[2]);
	page_compat_unlock(pc);
	return ret;
}

asmlinkage long __arm64_sys_swipterm_madvise(const struct pt_regs *regs)
{
	struct swipterm_page_compat *pc = current->mm->context.page_compat;
	unsigned long addr = untagged_addr(regs->regs[0]);
	long ret;

	if (likely(!pc))
		return __arm64_sys_madvise(regs);
	page_compat_lock(pc);
	ret = compat_madvise(pc, addr, regs->regs[1], regs->regs[2]);
	page_compat_unlock(pc);
	return ret;
}

asmlinkage long __arm64_sys_swipterm_mremap(const struct pt_regs *regs)
{
	struct swipterm_page_compat *pc = current->mm->context.page_compat;
	long ret;

	if (likely(!pc))
		return __arm64_sys_mremap(regs);
	page_compat_lock(pc);
	ret = compat_mremap(pc, untagged_addr(regs->regs[0]), regs->regs[1],
			    regs->regs[2], regs->regs[3],
			    untagged_addr(regs->regs[4]));
	page_compat_unlock(pc);
	return ret;
}

asmlinkage long __arm64_sys_swipterm_mincore(const struct pt_regs *regs)
{
	struct swipterm_page_compat *pc = current->mm->context.page_compat;
	unsigned long addr = untagged_addr(regs->regs[0]);
	long ret;

	if (likely(!pc))
		return __arm64_sys_mincore(regs);
	page_compat_lock(pc);
	ret = compat_mincore(pc, addr, regs->regs[1],
			     (unsigned char __user *)regs->regs[2]);
	page_compat_unlock(pc);
	return ret;
}

asmlinkage long __arm64_sys_swipterm_msync(const struct pt_regs *regs)
{
	unsigned long addr = untagged_addr(regs->regs[0]);
	unsigned long len = regs->regs[1], first = addr & PAGE_MASK;

	if (likely(!current->mm->context.page_compat))
		return __arm64_sys_msync(regs);
	if (addr & (SUB_SIZE - 1))
		return -EINVAL;
	if (addr + len < addr)
		return -ENOMEM;
	return call(__arm64_sys_msync, first, PAGE_ALIGN(addr + len) - first,
		    regs->regs[2], 0, 0);
}

asmlinkage long __arm64_sys_swipterm_prctl(const struct pt_regs *regs)
{
	if ((int)regs->regs[0] != PR_SWIPTERM_FORCE_PAGE_COMPAT)
		return __arm64_sys_prctl(regs);
	if (regs->regs[1] || regs->regs[2] || regs->regs[3] || regs->regs[4])
		return -EINVAL;
	WRITE_ONCE(current->mm->context.force_page_compat, true);
	return 0;
}

unsigned long swipterm_elf_min_align(void)
{
	struct mm_struct *mm = current->mm;

	return mm && mm->context.page_compat ? SUB_SIZE : PAGE_SIZE;
}

unsigned long swipterm_elf_vm_mmap(struct file *file, unsigned long addr,
				   unsigned long len, unsigned long prot,
				   unsigned long flags, unsigned long off)
{
	struct swipterm_page_compat *pc = current->mm->context.page_compat;
	unsigned long ret;

	if (!pc)
		return vm_mmap(file, addr, len, prot, flags, off);
	if (mdwe_denies_map(user_prot(prot)))
		return -EACCES;
	page_compat_lock(pc);
	ret = compat_mmap(pc, file, addr, len, prot, flags, off);
	page_compat_unlock(pc);
	return ret;
}

int swipterm_elf_vm_munmap(unsigned long addr, size_t len)
{
	struct swipterm_page_compat *pc = current->mm->context.page_compat;
	int ret;

	if (!pc)
		return vm_munmap(addr, len);
	if (!len)
		return 0;
	page_compat_lock(pc);
	ret = compat_munmap(pc, addr, len);
	page_compat_unlock(pc);
	return ret;
}

int swipterm_elf_vm_brk_flags(unsigned long addr, unsigned long len,
			      unsigned long flags)
{
	struct swipterm_page_compat *pc = current->mm->context.page_compat;
	unsigned long ret;

	if (!pc)
		return vm_brk_flags(addr, len, flags);
	if (!len)
		return 0;
	page_compat_lock(pc);
	ret = compat_mmap(pc, NULL, addr, len,
			  PROT_READ | PROT_WRITE |
			  (flags & VM_EXEC ? PROT_EXEC : 0),
			  MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, 0);
	page_compat_unlock(pc);
	return IS_ERR_VALUE(ret) ? ret : 0;
}

/* Segments a 16K mapping cannot place: 4K alignment, offsets incongruent to PAGE_SIZE or pages shared by segments. */
static bool elf_needs_page_compat(const struct elf64_phdr *phdr, int count)
{
	unsigned long end = 0;

	for (; count > 0; count--, phdr++) {
		if (phdr->p_type != PT_LOAD)
			continue;
		if ((phdr->p_align > 1 && phdr->p_align < PAGE_SIZE) ||
		    ((phdr->p_vaddr - phdr->p_offset) & ~PAGE_MASK) ||
		    (phdr->p_vaddr & PAGE_MASK) < end)
			return true;
		end = PAGE_ALIGN(phdr->p_vaddr + phdr->p_memsz);
	}
	return false;
}

int swipterm_elf_setup_page_compat(struct elf64_hdr *ex,
				   struct elf64_phdr *phdr,
				   struct elf64_hdr *interp_ex,
				   struct elf64_phdr *interp_phdr)
{
	struct mm_struct *mm = current->mm;
	struct swipterm_page_compat *pc;

	if (!mm->context.force_page_compat &&
	    !elf_needs_page_compat(phdr, ex->e_phnum) &&
	    !(interp_ex && elf_needs_page_compat(interp_phdr,
						 interp_ex->e_phnum)))
		return 0;
	pc = page_compat_alloc();
	if (!pc)
		return -ENOMEM;
	mm->context.page_compat = pc;
	return 0;
}
