// SPDX-License-Identifier: GPL-2.0-only
#include <linux/export.h>
#include <linux/mutex.h>
#include <linux/futex.h>
#include <linux/irqflags.h>
#include <linux/mm.h>
#include <linux/pgtable.h>
#include <linux/uaccess.h>

#include <asm/cacheflush.h>
#include <asm/futex.h>
#include <asm/sections.h>

static void *user_kaddr(unsigned long addr, bool write)
{
	struct mm_struct *mm = current->mm;
	unsigned long pfn;
	pgd_t *pgdp, pgd;
	p4d_t *p4dp, p4d;
	pud_t *pudp, pud;
	pmd_t *pmdp, pmd;
	pte_t pte;

	lockdep_assert_irqs_disabled();

	if (!mm || addr >= TASK_SIZE_MAX)
		return NULL;

	pgdp = pgd_offset(mm, addr);
	pgd = pgdp_get(pgdp);
	if (pgd_none(pgd) || pgd_bad(pgd))
		return NULL;
	p4dp = p4d_offset_lockless(pgdp, pgd, addr);
	p4d = p4dp_get(p4dp);
	if (p4d_none(p4d) || p4d_bad(p4d))
		return NULL;
	pudp = pud_offset_lockless(p4dp, p4d, addr);
	pud = pudp_get(pudp);
	if (!pud_present(pud) || pud_bad(pud))
		return NULL;
	pmdp = pmd_offset_lockless(pudp, pud, addr);
	pmd = pmdp_get_lockless(pmdp);
	if (!pmd_present(pmd))
		return NULL;

	if (pmd_leaf(pmd)) {
		if (!pmd_access_permitted(pmd, write) || !pmd_young(pmd) ||
		    (write && !pmd_dirty(pmd)))
			return NULL;
		pfn = pmd_pfn(pmd) + ((addr & ~PMD_MASK) >> PAGE_SHIFT);
	} else {
		if (pmd_bad(pmd))
			return NULL;
		pte = ptep_get_lockless(pte_offset_kernel(&pmd, addr));
		if (!pte_access_permitted(pte, write) || !pte_young(pte) ||
		    (write && !pte_dirty(pte)))
			return NULL;
		pfn = pte_pfn(pte);
	}

	if (!pfn_valid(pfn))
		return NULL;
	return pfn_to_kaddr(pfn) + offset_in_page(addr);
}

static size_t page_chunk(unsigned long addr, size_t n)
{
	return min_t(size_t, n, PAGE_SIZE - offset_in_page(addr));
}

unsigned long raw_copy_from_user(void *to, const void __user *from,
				 unsigned long n)
{
	unsigned long addr = (unsigned long)untagged_addr(from);
	unsigned long flags;

	while (n) {
		size_t chunk = page_chunk(addr, n);
		void *kaddr;

		local_irq_save(flags);
		kaddr = user_kaddr(addr, false);
		if (kaddr)
			memcpy(to, kaddr, chunk);
		local_irq_restore(flags);

		if (!kaddr) {
			if (uaccess_fault(addr, false))
				break;
			continue;
		}
		to += chunk;
		addr += chunk;
		n -= chunk;
	}
	return n;
}
EXPORT_SYMBOL(raw_copy_from_user);

unsigned long raw_copy_to_user(void __user *to, const void *from,
			       unsigned long n)
{
	unsigned long addr = (unsigned long)untagged_addr(to);
	unsigned long flags;

	while (n) {
		size_t chunk = page_chunk(addr, n);
		void *kaddr;

		local_irq_save(flags);
		kaddr = user_kaddr(addr, true);
		if (kaddr)
			memcpy(kaddr, from, chunk);
		local_irq_restore(flags);

		if (!kaddr) {
			if (uaccess_fault(addr, true))
				break;
			continue;
		}
		from += chunk;
		addr += chunk;
		n -= chunk;
	}
	return n;
}
EXPORT_SYMBOL(raw_copy_to_user);

unsigned long __clear_user(void __user *to, unsigned long n)
{
	unsigned long addr = (unsigned long)untagged_addr(to);
	unsigned long flags;

	while (n) {
		size_t chunk = page_chunk(addr, n);
		void *kaddr;

		local_irq_save(flags);
		kaddr = user_kaddr(addr, true);
		if (kaddr)
			memset(kaddr, 0, chunk);
		local_irq_restore(flags);

		if (!kaddr) {
			if (uaccess_fault(addr, true))
				break;
			continue;
		}
		addr += chunk;
		n -= chunk;
	}
	return n;
}
EXPORT_SYMBOL(__clear_user);

int __get_user_fn(size_t size, const void __user *from, void *to)
{
	unsigned long addr = (unsigned long)untagged_addr(from);
	unsigned long flags;
	void *kaddr;

	if (!IS_ALIGNED(addr, size))
		return raw_copy_from_user(to, from, size) ? -EFAULT : 0;

	for (;;) {
		local_irq_save(flags);
		kaddr = user_kaddr(addr, false);
		if (kaddr) {
			switch (size) {
			case 1:
				*(u8 *)to = READ_ONCE(*(u8 *)kaddr);
				break;
			case 2:
				*(u16 *)to = READ_ONCE(*(u16 *)kaddr);
				break;
			case 4:
				*(u32 *)to = READ_ONCE(*(u32 *)kaddr);
				break;
			case 8:
				*(u64 *)to = READ_ONCE(*(u64 *)kaddr);
				break;
			}
		}
		local_irq_restore(flags);

		if (kaddr)
			return 0;
		if (uaccess_fault(addr, false)) {
			memset(to, 0, size);
			return -EFAULT;
		}
	}
}
EXPORT_SYMBOL(__get_user_fn);

int __put_user_fn(size_t size, void __user *to, void *from)
{
	unsigned long addr = (unsigned long)untagged_addr(to);
	unsigned long flags;
	void *kaddr;

	if (!IS_ALIGNED(addr, size))
		return raw_copy_to_user(to, from, size) ? -EFAULT : 0;

	for (;;) {
		local_irq_save(flags);
		kaddr = user_kaddr(addr, true);
		if (kaddr) {
			switch (size) {
			case 1:
				WRITE_ONCE(*(u8 *)kaddr, *(u8 *)from);
				break;
			case 2:
				WRITE_ONCE(*(u16 *)kaddr, *(u16 *)from);
				break;
			case 4:
				WRITE_ONCE(*(u32 *)kaddr, *(u32 *)from);
				break;
			case 8:
				WRITE_ONCE(*(u64 *)kaddr, *(u64 *)from);
				break;
			}
		}
		local_irq_restore(flags);

		if (kaddr)
			return 0;
		if (uaccess_fault(addr, true))
			return -EFAULT;
	}
}
EXPORT_SYMBOL(__put_user_fn);

long strncpy_from_user(char *dst, const char __user *src, long count)
{
	unsigned long addr = (unsigned long)untagged_addr(src);
	unsigned long flags;
	long copied = 0;

	if (unlikely(count <= 0))
		return 0;

	might_fault();

	while (copied < count) {
		size_t chunk = page_chunk(addr, count - copied);
		size_t len = 0;
		char *kaddr;

		local_irq_save(flags);
		kaddr = user_kaddr(addr, false);
		if (kaddr) {
			len = strnlen(kaddr, chunk);
			if (len < chunk) {
				memcpy(dst + copied, kaddr, len + 1);
				local_irq_restore(flags);
				return copied + len;
			}
			memcpy(dst + copied, kaddr, chunk);
		}
		local_irq_restore(flags);

		if (!kaddr) {
			if (uaccess_fault(addr, false))
				return -EFAULT;
			continue;
		}
		copied += chunk;
		addr += chunk;
	}
	return copied;
}
EXPORT_SYMBOL(strncpy_from_user);

long strnlen_user(const char __user *src, long count)
{
	unsigned long addr = (unsigned long)untagged_addr(src);
	unsigned long flags;
	long seen = 0;

	if (unlikely(count <= 0))
		return 0;

	might_fault();

	while (seen < count) {
		size_t chunk = page_chunk(addr, count - seen);
		size_t len = 0;
		void *kaddr;

		local_irq_save(flags);
		kaddr = user_kaddr(addr, false);
		if (kaddr)
			len = strnlen(kaddr, chunk);
		local_irq_restore(flags);

		if (!kaddr) {
			if (uaccess_fault(addr, false))
				return 0;
			continue;
		}
		if (len < chunk)
			return seen + len + 1;
		seen += chunk;
		addr += chunk;
	}
	return count + 1;
}
EXPORT_SYMBOL(strnlen_user);

int arch_futex_atomic_op_inuser(int op, int oparg, int *oval, u32 __user *uaddr)
{
	unsigned long flags;
	int oldval = 0, ret = 0;
	atomic_t *kaddr;

	if (!access_ok(uaddr, sizeof(u32)))
		return -EFAULT;

	local_irq_save(flags);
	kaddr = user_kaddr((unsigned long)untagged_addr(uaddr), true);
	if (!kaddr) {
		ret = -EFAULT;
		goto out;
	}

	switch (op) {
	case FUTEX_OP_SET:
		oldval = atomic_xchg(kaddr, oparg);
		break;
	case FUTEX_OP_ADD:
		oldval = atomic_fetch_add(oparg, kaddr);
		break;
	case FUTEX_OP_OR:
		oldval = atomic_fetch_or(oparg, kaddr);
		break;
	case FUTEX_OP_ANDN:
		oldval = atomic_fetch_andnot(oparg, kaddr);
		break;
	case FUTEX_OP_XOR:
		oldval = atomic_fetch_xor(oparg, kaddr);
		break;
	default:
		ret = -ENOSYS;
	}
out:
	local_irq_restore(flags);

	if (!ret)
		*oval = oldval;
	return ret;
}

int futex_atomic_cmpxchg_inatomic(u32 *uval, u32 __user *uaddr,
				  u32 oldval, u32 newval)
{
	unsigned long flags;
	u32 *kaddr;

	if (!access_ok(uaddr, sizeof(u32)))
		return -EFAULT;

	local_irq_save(flags);
	kaddr = user_kaddr((unsigned long)untagged_addr(uaddr), true);
	if (kaddr)
		*uval = cmpxchg(kaddr, oldval, newval);
	local_irq_restore(flags);

	return kaddr ? 0 : -EFAULT;
}

static bool in_kernel_section(unsigned long start, unsigned long end)
{
	return (start >= (unsigned long)_stext && end <= (unsigned long)_etext) ||
	       (start >= (unsigned long)__start_rodata && end <= (unsigned long)__end_rodata) ||
	       (start >= (unsigned long)_sdata && end <= (unsigned long)_edata) ||
	       (start >= (unsigned long)__bss_start && end <= (unsigned long)__bss_stop);
}

bool copy_from_kernel_nofault_allowed(const void *unsafe_src, size_t size)
{
	unsigned long start = (unsigned long)unsafe_src;
	unsigned long end = start + size;

	if (!size || end < start)
		return false;
	return in_kernel_section(start, end) ||
	       (virt_addr_valid((void *)start) && virt_addr_valid((void *)(end - 1))) ||
	       swipterm_vmap_range_valid(start, end, false);
}

bool swipterm_kernel_write_allowed(const void *unsafe_dst, size_t size)
{
	unsigned long start = (unsigned long)unsafe_dst;
	unsigned long end = start + size;

	if (!size || end < start)
		return false;
	return (start >= (unsigned long)_sdata && end <= (unsigned long)_edata) ||
	       (start >= (unsigned long)__bss_start && end <= (unsigned long)__bss_stop) ||
	       (virt_addr_valid((void *)start) && virt_addr_valid((void *)(end - 1))) ||
	       swipterm_vmap_range_valid(start, end, true);
}
