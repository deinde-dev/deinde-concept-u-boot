/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * (C) Copyright 2000-2009
 * Wolfgang Denk, DENX Software Engineering, wd@denx.de.
 *
 * Copy the startup prototype, previously defined in common.h
 * Copyright (C) 2018, STMicroelectronics - All Rights Reserved
 */

#ifndef __INIT_H_
#define __INIT_H_	1

#ifndef __ASSEMBLY__		/* put C only stuff in this section */

#include <linux/types.h>

struct ram_alias_check {
	void *probe_addr;
	void *alias_addr;
	long size;
};

/*
 * In case of the EFI app and the EFI payload the UEFI firmware provides the
 * low-level initialisation. An emulated client does its own, so this checks
 * the two modes which really are started by EFI, not CONFIG_EFI_CLIENT.
 */
#if defined(CONFIG_EFI_APP) || defined(CONFIG_EFI_STUB)
#define ll_boot_init()	false
#else
#include <asm/global_data.h>

#define ll_boot_init()	(!(gd->flags & GD_FLG_SKIP_LL_INIT))
#endif

/*
 * Function Prototypes
 */

/* common/board_f.c */
void board_init_f(ulong dummy);

/**
 * arch_cpu_init() - basic CPU-dependent setup for SPL
 *
 * SoCs or boards which need this call it from their own SPL code. It should
 * handle any CPU- or SoC-specific init needed to continue the init sequence.
 *
 * U-Boot proper does not call this function. Use a spy for EVT_MACH_CPU_INIT
 * there.
 *
 * Return: 0 on success, otherwise error
 */
int arch_cpu_init(void);

/**
 * arch_fsp_init() - perform post-relocation firmware support package init
 *
 * Where U-Boot relies on binary blobs to handle part of the system init, this
 * function can be used to set up the blobs. This is used on some Intel
 * platforms.
 *
 * Return: 0
 */
int arch_fsp_init_r(void);

int dram_init(void);

/**
 * dram_init_banksize() - Set up DRAM bank sizes in SPL
 *
 * This can be implemented by boards to set up the DRAM bank information in
 * gd->dram[] It is only used in SPL and is called after dram_init()
 *
 * If this is not provided, a default implementation reads the banks from the
 * /memory node in the devicetree, if CONFIG_OF_DRAM_BANKS is enabled and SPL
 * has a devicetree. Otherwise it does nothing.
 *
 * U-Boot proper sets up the banks itself, then sends EVT_DRAM_BANKS so that a
 * spy can update them.
 *
 * Return: 0 if OK, -ve on error
 */
int dram_init_banksize(void);

long get_ram_size(long *base, long size);
long probe_ram_size_by_alias(const struct ram_alias_check *checks);
phys_size_t get_effective_memsize(void);

/**
 * arch_setup_dest_addr() - Fix up initial reloc address
 *
 * This is called in generic board init sequence in common/board_f.c at the end
 * of the setup_dest_addr() initcall. Each architecture could provide this
 * function to make adjustments to the initial reloc address.
 *
 * If an implementation is not provided, it will just be a nop stub.
 *
 * Return: 0 if OK
 */
int arch_setup_dest_addr(void);

/**
 * arch_reserve_stacks() - Reserve all necessary stacks
 *
 * This is used in generic board init sequence in common/board_f.c. Each
 * architecture could provide this function to tailor the required stacks.
 *
 * On entry gd->start_addr_sp is pointing to the suggested top of the stack.
 * The callee ensures gd->start_add_sp is 16-byte aligned, so architectures
 * require only this can leave it untouched.
 *
 * On exit gd->start_addr_sp and gd->irq_sp should be set to the respective
 * positions of the stack. The stack pointer(s) will be set to this later.
 * gd->irq_sp is only required, if the architecture needs it.
 *
 * Return: 0 if no error
 */
int arch_reserve_stacks(void);

/**
 * arm_reserve_mmu() - Reserve memory for the MMU translation table
 *
 * This moves gd->relocaddr down to make space for the table and records its
 * position in gd->arch. SoCs and boards can override the default version if
 * they need something else. It is only available on ARM.
 *
 * Return: 0 if OK, -ve on error
 */
int arm_reserve_mmu(void);

/**
 * x86_reserve_mem() - Reserve memory for x86-specific tables
 *
 * This reserves space for tables which must survive relocation, such as the
 * MRC cache, the ACPI tables or the information provided by EFI. It is only
 * available on x86.
 *
 * On entry gd->start_addr_sp points to the lowest address in use. This function
 * moves it down as needed.
 *
 * Return: 0 if OK, -ve on error
 */
int x86_reserve_mem(void);

/**
 * arch_setup_bdinfo() - Architecture dependent boardinfo setup
 *
 * Architecture-specific routine for populating various boardinfo fields of
 * gd->bd. It is called during the generic board init sequence.
 *
 * If an implementation is not provided, it will just be a nop stub.
 *
 * Return: 0 if OK
 */
int arch_setup_bdinfo(void);

/**
 * setup_bdinfo() - Generic boardinfo setup
 *
 * Routine for populating various generic boardinfo fields of
 * gd->bd. It is called during the generic board init sequence.
 *
 * Return: 0 if OK
 */
int setup_bdinfo(void);

/**
 * save_prev_bl_data - Save prev bl data in env vars.
 *
 * When u-boot is chain-loaded, save previous bootloader data,
 * like initramfs address to environment variables.
 *
 * This is only available if CONFIG_SAVE_PREV_BL_FDT_ADDR or
 * CONFIG_SAVE_PREV_BL_INITRAMFS_START_ADDR is enabled
 *
 * Return: 0 if ok; -ENODATA on error
 */
int save_prev_bl_data(void);

#if defined(CONFIG_SAVE_PREV_BL_INITRAMFS_START_ADDR) || \
defined(CONFIG_SAVE_PREV_BL_FDT_ADDR)
/**
 * get_prev_bl_fdt_addr - When u-boot is chainloaded, get the address
 * of the FDT passed by the previous bootloader.
 *
 * Return: the address of the FDT passed by the previous bootloader
 * or 0 if not found.
 */
phys_addr_t get_prev_bl_fdt_addr(void);
#else
#define get_prev_bl_fdt_addr() 0LLU
#endif

/**
 * pci_ep_init() - Initialize pci endpoint devices
 *
 * It is called during the generic post-relocation init sequence.
 *
 * Return: 0 if OK
 */
int pci_ep_init(void);

/**
 * pci_init() - Enumerate pci devices
 *
 * It is called during the generic post-relocation init sequence to enumerate
 * pci buses. This is needed, for instance, in the case of DM PCI-based
 * Ethernet devices, which will not be detected without having the enumeration
 * performed earlier.
 *
 * Return: 0 if OK
 */
int pci_init(void);

/**
 * init_cache_f_r() - Turn on the cache in preparation for relocation
 *
 * Return: 0 if OK, -ve on error
 */
int init_cache_f_r(void);

#if !IS_ENABLED(CONFIG_CPU)
/**
 * print_cpuinfo() - Display information about the CPU
 *
 * Return: 0 if OK, -ve on error
 */
int print_cpuinfo(void);
#endif
int timer_init(void);

/**
 * dma_timer_init() - Set up the ColdFire DMA timer
 *
 * This installs an interrupt handler and counts the ticks in a variable, so it
 * must be called after relocation, once interrupts are set up. It is only
 * available with CONFIG_MCFTMR
 *
 * Return: 0 (always succeeds)
 */
int dma_timer_init(void);

/**
 * ulong board_init_f_alloc_reserve - allocate reserved area
 * @top: top of the reserve area, growing down.
 *
 * This function is called by each architecture very early in the start-up
 * code to allow the C runtime to reserve space on the stack for writable
 * 'globals' such as GD and the malloc arena.
 *
 * Return: bottom of reserved area
 */
ulong board_init_f_alloc_reserve(ulong top);

/**
 * board_init_f_init_reserve - initialize the reserved area(s)
 * @base:	top from which reservation was done
 *
 * This function is called once the C runtime has allocated the reserved
 * area on the stack. It must initialize the GD at the base of that area.
 */
void board_init_f_init_reserve(ulong base);

struct global_data;

/**
 * arch_setup_gd() - Set up the global_data pointer
 * @gd_ptr: Pointer to global data
 *
 * This pointer is special in some architectures and cannot easily be assigned
 * to. For example on x86 it is implemented by adding a specific record to its
 * Global Descriptor Table! So we we provide a function to carry out this task.
 * For most architectures this can simply be:
 *
 *    gd = gd_ptr;
 */
void arch_setup_gd(struct global_data *gd_ptr);

/* common/board_r.c */
#ifdef CONFIG_ULIB
void board_init_r(struct global_data *id, ulong dest_addr);
#else
void board_init_r(struct global_data *id, ulong dest_addr)
	__attribute__ ((noreturn));
#endif

/**
 * board_init() - Set up the board
 *
 * This is called just after driver model is ready. It is only available with
 * CONFIG_BOARD_INIT
 *
 * Return: 0 if OK, other value on error, in which case booting stops
 */
int board_init(void);

/**
 * cpu_init_r() - Set up the higher-level parts of the CPU
 *
 * This is called after relocation, once the flash is ready. It is only
 * available with CONFIG_CPU_INIT_R
 *
 * Return: 0 if OK, other value on error, in which case booting stops
 */
int cpu_init_r(void);

/**
 * fixup_cpu() - Update the CPU information after relocation
 *
 * Point to the copy of the CPU information in RAM and fill in the number of
 * cores, if not already known, to save reading it each time. This is only
 * available with CONFIG_MPC85xx
 *
 * Return: 0 (always succeeds)
 */
int fixup_cpu(void);

/**
 * flash_setup() - Set up the NOR flash
 *
 * This probes the flash, shows its size and records its details in the board
 * info. It does nothing if is_flash_available() says that the flash cannot be
 * used. It is only available with CONFIG_MTD_NOR_FLASH
 *
 * Return: 0 (always)
 */
int flash_setup(void);

int mac_read_from_eeprom(void);

/**
 *  serial_read_from_eeprom - read the serial number from EEPROM
 *
 *  This function reads the serial number from the EEPROM and sets the
 *  appropriate environment variable.
 *
 *  The environment variable is only set if it has not been set
 *  already. This ensures that any user-saved variables are never
 *  overwritten.
 *
 *  This function must be called after relocation.
 */
int serial_read_from_eeprom(int devnum);
int set_cpu_clk_info(void);
int arch_early_init_r(void);
int arch_misc_init(void);

/* common/board_info.c */
/**
 * show_board_info() - Show board information
 *
 * Check sysinfo for board information. Failing that if the root node of the DTB
 * has a "model" property, show it.
 *
 * Then send EVT_SHOW_BOARD_INFO so that the board can add its own information.
 *
 * Return 0 if OK, -ve on error
 */
int show_board_info(void);

int board_early_init_f(void);

/**
 * arch_initr_trap() - Init traps
 *
 * Arch specific routine for initializing traps. It is called during the
 * generic board init sequence, after relocation.
 *
 * Return: 0 if OK
 */
int arch_initr_trap(void);

/**
 * init_addr_map()
 *
 * Initialize non-identity virtual-physical memory mappings for 32bit CPUs.
 * It is called during the generic board init sequence, after relocation.
 *
 * Return: 0 if OK
 */
int init_addr_map(void);

/**
 * main_loop() - Enter the main loop of U-Boot
 *
 * This normally runs the command line.
 */
void main_loop(void);

/**
 * relocate_code() - Copy U-Boot to RAM and jump to the copy
 *
 * This is not used with CONFIG_BOARD_INIT_F_R. On ARM it is only called from
 * assembly code, where it takes just the relocation address and returns to an
 * address set up by the caller
 *
 * @start_addr_sp: New stack pointer to use
 * @new_gd: New global_data pointer to use
 * @relocaddr: Address to copy U-Boot to
 */
void relocate_code(ulong start_addr_sp, struct global_data *new_gd,
		   ulong relocaddr)
	__attribute__ ((noreturn));

/**
 * board_init_f_r_trampoline() - Switch to a new stack and run board_init_f_r()
 *
 * This is only available with CONFIG_BOARD_INIT_F_R
 *
 * @sp: New stack pointer to use
 */
void board_init_f_r_trampoline(ulong sp) __attribute__ ((noreturn));

/**
 * board_init_f_r_trampoline64() - Switch to a new stack, for 64-bit x86
 *
 * This is the 64-bit version of board_init_f_r_trampoline()
 *
 * @new_gd: New global_data pointer to use
 * @sp: New stack pointer to use
 */
void board_init_f_r_trampoline64(struct global_data *new_gd, ulong sp)
	__attribute__ ((noreturn));

/* Show arch-specific information for the 'bd' command */
void arch_print_bdinfo(void);

struct bd_info;

/**
 * bdinfo_print_all() - Show all the board information
 *
 * This prints the same listing as the 'bdinfo' command with no option.
 *
 * @bd: Board information to show
 * Return: 0 (always succeeds)
 */
int bdinfo_print_all(struct bd_info *bd);

/**
 * ulib_init_with_data() - set up the U-Boot library
 *
 * @progname: Program name to use, typically argv[0]
 * @data: Global data (must remain valid until the program exits)
 * Return: 0 if OK, -ve error code on error
 */
int ulib_init_with_data(char *progname, struct global_data *data);

/**
 * ulib_has_main() - check whether an example main() is linked
 *
 * This weak function returns false by default.  Example programs override it
 * to return true so that U-Boot can set GD_FLG_ULIB and jump to main() after
 * initialisation.
 *
 * This is only available with CONFIG_ULIB
 *
 * Return: true if an example main() is present, false otherwise
 */
bool ulib_has_main(void);

/**
 * main() - main program called from ulib
 *
 * When ulib has to start up the machine, it calls main() when it is finished.
 */
int main(void);

#endif	/* __ASSEMBLY__ */
/* Put only stuff here that the assembler can digest */

#endif	/* __INIT_H_ */
