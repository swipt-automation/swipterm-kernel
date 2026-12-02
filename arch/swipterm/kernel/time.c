// SPDX-License-Identifier: GPL-2.0-only
#include <linux/clockchips.h>
#include <linux/clocksource.h>
#include <linux/delay.h>
#include <linux/init.h>
#include <linux/interrupt.h>
#include <linux/sched_clock.h>
#include <linux/timekeeping.h>

#include <asm/host.h>
#include <asm/irq.h>
#include <asm/setup.h>

static DEFINE_PER_CPU(struct clock_event_device, timer_event);

static u64 notrace counter_read(struct clocksource *cs)
{
	return swipterm_host_counter();
}

static u64 notrace sched_clock_read(void)
{
	return swipterm_host_counter();
}

/* Same counter EL0 reads as CNTVCT_EL0. */
static struct clocksource counter_clocksource = {
	.name		= "arch_sys_counter",
	.rating		= 400,
	.read		= counter_read,
	.mask		= CLOCKSOURCE_MASK(56),
	.flags		= CLOCK_SOURCE_IS_CONTINUOUS,
	.vdso_clock_mode = VDSO_CLOCKMODE_ARCHTIMER,
};

static int timer_set_next(unsigned long delta, struct clock_event_device *evt)
{
	swipterm_host_timer_set(swipterm_host_counter() + delta);
	return 0;
}

static int timer_stop(struct clock_event_device *evt)
{
	swipterm_host_timer_set(U64_MAX);
	return 0;
}

void swipterm_timer_interrupt(void)
{
	struct clock_event_device *evt = this_cpu_ptr(&timer_event);

	if (evt->event_handler)
		evt->event_handler(evt);
}

void swipterm_timer_cpu_init(void)
{
	struct clock_event_device *evt = this_cpu_ptr(&timer_event);

	evt->name = "swipterm";
	evt->features = CLOCK_EVT_FEAT_ONESHOT;
	evt->rating = 400;
	evt->cpumask = cpumask_of(smp_processor_id());
	evt->set_next_event = timer_set_next;
	evt->set_state_shutdown = timer_stop;
	evt->set_state_oneshot_stopped = timer_stop;
	clockevents_config_and_register(evt, boot_params.counter_frequency,
					1, LONG_MAX);
}

void read_persistent_clock64(struct timespec64 *ts)
{
	*ts = ns_to_timespec64(swipterm_host_realtime_ns());
}

void __init time_init(void)
{
	lpj_fine = boot_params.counter_frequency / HZ;
	sched_clock_register(sched_clock_read, 56,
			     boot_params.counter_frequency);
	if (clocksource_register_hz(&counter_clocksource,
				    boot_params.counter_frequency))
		panic("Failed to register the clocksource\n");
	swipterm_timer_cpu_init();
}

void __delay(unsigned long cycles)
{
	u64 start = swipterm_host_counter();

	while (swipterm_host_counter() - start < cycles)
		cpu_relax();
}
EXPORT_SYMBOL(__delay);

void __udelay(unsigned long usecs)
{
	__delay(mul_u64_u64_div_u64(usecs, boot_params.counter_frequency,
				    USEC_PER_SEC) + 1);
}
EXPORT_SYMBOL(__udelay);

void __ndelay(unsigned long nsecs)
{
	__delay(mul_u64_u64_div_u64(nsecs, boot_params.counter_frequency,
				    NSEC_PER_SEC) + 1);
}
EXPORT_SYMBOL(__ndelay);
