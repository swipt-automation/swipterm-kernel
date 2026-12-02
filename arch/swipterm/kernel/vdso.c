// SPDX-License-Identifier: GPL-2.0-only
#include <linux/elf.h>
#include <linux/gfp.h>
#include <linux/mm.h>
#include <linux/sched.h>
#include <linux/slab.h>
#include <linux/stop_machine.h>
#include <linux/time_namespace.h>
#include <linux/timekeeper_internal.h>
#include <vdso/datapage.h>
#include <vdso/helpers.h>
#include <vdso/vsyscall.h>

#include <asm/vdso.h>

static union vdso_data_store vdso_data_boot __page_aligned_data;
struct vdso_data *vdso_data = vdso_data_boot.data;

static unsigned long vdso_pages __ro_after_init;

static int vdso_mremap(const struct vm_special_mapping *sm,
		       struct vm_area_struct *new_vma)
{
	current->mm->context.vdso = (void *)new_vma->vm_start;
	return 0;
}

static vm_fault_t vvar_fault(const struct vm_special_mapping *sm,
			     struct vm_area_struct *vma, struct vm_fault *vmf)
{
	struct page *timens_page = find_timens_vvar_page(vma);
	unsigned long pfn;

	switch (vmf->pgoff) {
	case VVAR_DATA_PAGE_OFFSET:
		if (timens_page)
			pfn = page_to_pfn(timens_page);
		else
			pfn = virt_to_pfn(vdso_data);
		break;
#ifdef CONFIG_TIME_NS
	case VVAR_TIMENS_PAGE_OFFSET:
		if (!timens_page)
			return VM_FAULT_SIGBUS;
		pfn = virt_to_pfn(vdso_data);
		break;
#endif
	default:
		return VM_FAULT_SIGBUS;
	}

	return vmf_insert_pfn(vma, vmf->address, pfn);
}

static struct vm_special_mapping vvar_mapping __ro_after_init = {
	.name	= "[vvar]",
	.fault	= vvar_fault,
};

static struct vm_special_mapping vdso_mapping __ro_after_init = {
	.name	= "[vdso]",
	.mremap	= vdso_mremap,
};

#ifdef CONFIG_TIME_NS
struct vdso_data *arch_get_vdso_data(void *vvar_page)
{
	return vvar_page;
}

int vdso_join_timens(struct task_struct *task, struct time_namespace *ns)
{
	struct mm_struct *mm = task->mm;
	struct vm_area_struct *vma;
	VMA_ITERATOR(vmi, mm, 0);

	mmap_read_lock(mm);
	for_each_vma(vmi, vma) {
		if (vma_is_special_mapping(vma, &vvar_mapping))
			zap_vma_pages(vma);
	}
	mmap_read_unlock(mm);
	return 0;
}
#endif

static int __init vdso_data_move(void *page)
{
	memcpy(page, vdso_data, PAGE_SIZE);
	vdso_data = page;
	return 0;
}

static int __init vdso_init(void)
{
	size_t size = vdso_end - vdso_start;
	struct page **pages;
	void *data, *code;
	int i;

	if (memcmp(vdso_start, ELFMAG, SELFMAG))
		panic("vDSO is not a valid ELF object");

	vdso_pages = size >> PAGE_SHIFT;
	pages = kcalloc(vdso_pages, sizeof(*pages), GFP_KERNEL);
	data = (void *)get_zeroed_page(GFP_KERNEL);
	code = alloc_pages_exact(size, GFP_KERNEL);
	if (!pages || !data || !code)
		panic("Failed to allocate the vDSO");

	memcpy(code, vdso_start, size);
	for (i = 0; i < vdso_pages; i++)
		pages[i] = virt_to_page(code + i * PAGE_SIZE);
	vdso_mapping.pages = pages;

	stop_machine(vdso_data_move, data, NULL);
	return 0;
}
arch_initcall(vdso_init);

int arch_setup_additional_pages(struct linux_binprm *bprm, int uses_interp)
{
	unsigned long vdso_base, text_len = vdso_pages << PAGE_SHIFT;
	struct mm_struct *mm = current->mm;
	void *ret;

	BUILD_BUG_ON(VVAR_NR_PAGES != __VVAR_PAGES);

	if (mmap_write_lock_killable(mm))
		return -EINTR;

	vdso_base = get_unmapped_area(NULL, 0,
				      text_len + VVAR_NR_PAGES * PAGE_SIZE, 0, 0);
	if (IS_ERR_VALUE(vdso_base)) {
		ret = ERR_PTR(vdso_base);
		goto fail;
	}

	ret = _install_special_mapping(mm, vdso_base, VVAR_NR_PAGES * PAGE_SIZE,
				       VM_READ | VM_MAYREAD | VM_PFNMAP,
				       &vvar_mapping);
	if (IS_ERR(ret))
		goto fail;

	vdso_base += VVAR_NR_PAGES * PAGE_SIZE;
	mm->context.vdso = (void *)vdso_base;
	ret = _install_special_mapping(mm, vdso_base, text_len,
				       VM_READ | VM_EXEC | VM_MAYREAD |
				       VM_MAYWRITE | VM_MAYEXEC,
				       &vdso_mapping);
	if (IS_ERR(ret))
		goto fail;

	mmap_write_unlock(mm);
	return 0;

fail:
	mm->context.vdso = NULL;
	mmap_write_unlock(mm);
	return PTR_ERR(ret);
}
