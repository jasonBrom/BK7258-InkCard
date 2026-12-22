/* Cortex-M33 host for integration tests, never included in the firmware. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
extern void initialise_monitor_handles(void);
extern uint8_t __stack, __bss_start__, __bss_end__;
extern int main(void);
static void trap(void)
{
    __asm volatile ("movs r0,#4\nmov r1,%0\nbkpt 0xab\n" : : "r"("M33 fault\n") : "r0","r1","memory");
    for(;;){}
}
void test_reset(void)
{
    /* MPS2 secure boot. The ELF loader initializes .data. */
    *(volatile uint32_t*)0xE000ED88u |= 15u<<20;
    __asm volatile ("dsb\nisb" ::: "memory");
    memset(&__bss_start__,0,(size_t)(&__bss_end__-&__bss_start__));
    initialise_monitor_handles();
    exit(main());
}
__attribute__((section(".vectors"),used))
static const uintptr_t vectors[]={
    (uintptr_t)&__stack, (uintptr_t)test_reset, (uintptr_t)trap, (uintptr_t)trap,
    (uintptr_t)trap,(uintptr_t)trap,(uintptr_t)trap,(uintptr_t)trap
};
