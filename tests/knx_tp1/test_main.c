/* T4-12: the fixture's KNX bit engine and frame layer (TestCase/KNX/knx_test.c)
 * on the PC, against a 1 us-step model of TIM12's PWM output and the TIM1
 * capture path.
 *
 * 1. A telegram goes out as exactly its logic-0 pulses, each a full 35 us
 *    starting on a bit boundary, however late the update interrupt runs. The
 *    0.19.1 engine wrote CCR1 for the period already under way, so after every
 *    logic 0 KNX_TX went high at the update and stayed high until the ISR
 *    cleared it: a stray pulse at the start of each logic-1 bit after a
 *    logic-0 bit. Its own receiver read those as extra logic 0s (2026-12-16,
 *    board ...0029: every telegram it sent came back as a bad frame starting
 *    38.FE.F0.00 for BC.FF.FA.0A, while the PC got it intact).
 * 2. A frame whose length never adds up ends where the bus went quiet: the
 *    acknowledge and the next telegram come out on their own instead of being
 *    glued onto it (the same day: a misread echo took the 0xCC and the first
 *    three octets of the next real telegram, which the board then lost).
 * 3. Good frames, their acknowledges and back-to-back frames still come out
 *    whole.
 * 4. The board's own telegram, echoed PB14 -> PA10 by a clean loop, decodes
 *    back with its check octet passing at any interrupt latency.
 * 5. knx.edges sees one falling and one rising edge per single pulse, and
 *    knx.hist on a clean loop reports no miss, every width 35 us and every
 *    TX -> RX delay the loop's own, even when the update interrupt is held
 *    off past the echo: the update ISR has the higher priority, so it stamps
 *    the pulse before the capture ISR times the echo (at equal priority the
 *    capture ISR, the lower IRQ number, ran first and judged the echo against
 *    the previous pulse).
 * 6. A falling edge the board did not cause never counts as a delay: the
 *    0.19.1 file timed any edge that landed within a bit period of a stale
 *    stamp (the 16-bit time base wraps every 65.5 ms), so a busy line filled
 *    d_avg with noise.
 * 7. KNX_TX's polarity (IAPServer/knx_tx_level.h). This file is built once per
 *    TX circuit (CMakeLists.txt: T4-12 the released one, idle low, pulse high;
 *    T4-12.txhigh the one under test, idle high, pulse low; T4-12.txhigh-
 *    blocking the same with KNX_TX_BLOCKING=1). Every check above counts
 *    pulses as "PB14 at the active level", so each runs for both. On top:
 *    PB14 sits at the idle level from the boot's safe output through the
 *    whole bring-up - the park, the timer set-up and the hand-over to the
 *    timer's alternate function never show the active level or a floating
 *    pin, not even for an instant - TIM12 CH1's polarity bit (CC1P) is set
 *    exactly when idle is high, and over the whole run PB14 is never floating
 *    and every active stretch is a whole 35 us.
 *
 * Interrupts: whatever holds the update ISR off for `latency` us (another
 * ISR, a critical section) holds the capture ISR off too; when both are
 * pending the NVIC runs the one with the higher priority first, ties going
 * to the lower IRQ number (TIM1_CC). One capture register: a second edge
 * before the capture ISR runs overwrites CCR3 and sets CC3OF.
 */
#include <stdlib.h>
#include <string.h>

#include "main.h"
#include "knx_test.h"

TIM_TypeDef  sim_tim1, sim_tim12;
GPIO_TypeDef sim_gpio[8];
RCC_TypeDef  sim_rcc;
uint32_t     sim_prio[2];
int          sim_pb14_mode = SIM_PIN_FLOAT;

/* What this build expects, from the switch itself rather than knx_tx_level.h,
 * so a header that maps it wrongly fails here. */
#ifndef KNX_TX_IDLE_HIGH
#define KNX_TX_IDLE_HIGH 0
#endif
#define PB14_IDLE    ((uint8_t) (KNX_TX_IDLE_HIGH ? 1u : 0u))
#define PB14_ACTIVE  ((uint8_t) (KNX_TX_IDLE_HIGH ? 0u : 1u))
#define PB14_FLOAT   ((uint8_t) 2u)

void TIM8_BRK_TIM12_IRQHandler(void);
void TIM1_CC_IRQHandler(void);

static uint64_t t_us;
static uint32_t ccr1_active;           /* CCR1's shadow: what the output compares */
static int      latency = 1;           /* us from the update event to the ISR */
static int      pending_isr = -1;
static int      in_step;
static uint8_t  tx_wave[400000];       /* PB14 level (0, 1, PB14_FLOAT), one entry per us */

/* Over the whole run: microseconds PB14 floated, active stretches not 35 us
 * long, and the PB14 levels seen at the instant of a HAL call on it. */
static uint32_t pb14_float_us, pb14_bad_runs, pb14_runs, pb14_run_len;
static int      pb14_touches, pb14_touches_not_idle;

/* Loop: PB14 edges come back on PA10, inverted (/KNX_RX is active low). */
static int      loopback;
static const int echo_delay = 3;
#define RXQ 4096
static uint64_t rxq_t[RXQ];
static uint8_t  rxq_l[RXQ];
static int      rxq_h, rxq_n;

static void step(void);

/* PB14 as the pin sees it: the output data bit as a GPIO output; TIM12 CH1's
 * reference (active while CNT < CCR1) through its polarity as the alternate
 * function, nothing while the channel is off; floating otherwise. */
static uint8_t pb14_level(void)
{
	switch (sim_pb14_mode) {
	case SIM_PIN_OUTPUT:
		return (sim_gpio[1].ODR & GPIO_PIN_14) ? 1u : 0u;
	case SIM_PIN_AF:
		if ((sim_tim12.CCER & TIM_CCER_CC1E) == 0u) { return PB14_FLOAT; }
		return (uint8_t) ((sim_tim12.CNT < ccr1_active) ^ ((sim_tim12.CCER & TIM_CCER_CC1P) != 0u));
	default:
		return PB14_FLOAT;
	}
}

/* A HAL call changed PB14's mode, data or timer channel: the level right then. */
void sim_pb14_touched(void)
{
	uint8_t lv = pb14_level();

	pb14_touches++;
	if (lv != PB14_IDLE) {
		pb14_touches_not_idle++;
		printf("PB14 at %s after a HAL call at t=%llu us (idle is %u)\n",
		       (lv == PB14_FLOAT) ? "floating" : (lv ? "high" : "low"),
		       (unsigned long long) t_us, (unsigned) PB14_IDLE);
	}
}

/* A busy-wait on the tick must see time pass. */
uint32_t HAL_GetTick(void)
{
	if (!in_step) { step(); }
	return (uint32_t) (t_us / 1000u);
}

void HAL_Delay(uint32_t ms)
{
	uint64_t end = t_us + ms * 1000u + 1000u;
	while (t_us < end) { step(); }
}

/* A captured edge waiting for the capture ISR. */
static int cap_pend, cap_over;

static void run_tim1(void)
{
	sim_tim1.SR = TIM_SR_CC3IF | (cap_over ? TIM_SR_CC3OF : 0u);
	TIM1_CC_IRQHandler();
	sim_tim1.SR = 0;          /* reading CCR3 cleared CC3IF, the ISR CC3OF */
	cap_pend = 0;
	cap_over = 0;
}

/* The capture ISR first when it has the higher priority or ties (lower IRQn). */
static int tim1_first(void)
{
	return sim_prio[TIM1_CC_IRQn] <= sim_prio[TIM8_BRK_TIM12_IRQn];
}

static void rx_edge(uint16_t t, int level)
{
	if (level) { sim_gpio[0].IDR |= GPIO_PIN_10; } else { sim_gpio[0].IDR &= ~GPIO_PIN_10; }
	if (cap_pend) { cap_over = 1; }
	sim_tim1.CCR3 = t;
	cap_pend = 1;
	if (pending_isr < 0) { run_tim1(); }   /* nothing holds interrupts off */
}

/* One microsecond of both timers. With OC1PE set, CCR1 reaches the output
 * only at the update event; without it, every write is live. */
static void step(void)
{
	static uint8_t prev;
	int preload;
	uint8_t lv;

	in_step = 1;
	preload = (sim_tim12.CCMR1 & TIM_CCMR1_OC1PE) != 0u;
	sim_tim12.CNT++;
	if (sim_tim12.CNT > sim_tim12.ARR) {
		sim_tim12.CNT = 0;
		if (preload) { ccr1_active = sim_tim12.CCR1; }
		sim_tim12.SR |= TIM_SR_UIF;
		pending_isr = latency;
	}
	if (!preload) { ccr1_active = sim_tim12.CCR1; }
	if (pending_isr == 0) {
		pending_isr = -1;
		if (cap_pend && tim1_first()) { run_tim1(); }
		TIM8_BRK_TIM12_IRQHandler();
		if (!preload) { ccr1_active = sim_tim12.CCR1; }
		if (cap_pend) { run_tim1(); }
	} else if (pending_isr > 0) {
		pending_isr--;
	}

	lv = pb14_level();
	if (t_us < sizeof tx_wave) { tx_wave[t_us] = lv; }
	if (lv == PB14_FLOAT) { pb14_float_us++; }
	if (lv == PB14_ACTIVE) {
		pb14_run_len++;
	} else if (pb14_run_len != 0u) {
		pb14_runs++;
		if (pb14_run_len != 35u) { pb14_bad_runs++; }
		pb14_run_len = 0u;
	}
	/* The loop: an active stretch on PB14 is an active pulse on the bus, which
	 * comes back on /KNX_RX as LOW, whichever level PB14 used for it. */
	if (loopback && ((lv == PB14_ACTIVE) != (prev == PB14_ACTIVE)) && (rxq_n < RXQ)) {
		int k = (rxq_h + rxq_n) % RXQ;
		rxq_t[k] = t_us + (uint64_t) echo_delay;
		rxq_l[k] = (lv == PB14_ACTIVE) ? 0u : 1u;
		rxq_n++;
	}
	prev = lv;
	while ((rxq_n != 0) && (rxq_t[rxq_h] <= t_us)) {
		rx_edge((uint16_t) rxq_t[rxq_h], rxq_l[rxq_h]);
		rxq_h = (rxq_h + 1) % RXQ;
		rxq_n--;
	}

	t_us++;
	sim_tim1.CNT = (uint16_t) t_us;
	in_step = 0;
}

static void run_us(uint32_t us)
{
	while (us--) { step(); }
}

/* --- Received frames, as porttool_knx.c takes them ------------------------ */

static int  nframes;
static char frames[32][200];

static void poll_frames(void)
{
	uint8_t f[KNX_FRAME_MAX], n = 0, which = 0, bad = 0;

	while (KNX_Test_SessionPollFrame(f, &n, sizeof f, &which, &bad)) {
		char *p;
		if (nframes >= 32) { return; }
		p = frames[nframes++];
		p += sprintf(p, "n=%u %s ", n, (which == KNX_FRAME_CRC_RAW) ? "raw"
		                             : (which == KNX_FRAME_CRC_INV) ? "inv" : "bad");
		for (int i = 0; i < n; i++) { p += sprintf(p, "%s%02X", i ? "." : "", f[i]); }
	}
}

/* --- Bus pulses from other senders ----------------------------------------- */

static uint64_t evs[20000];
static int      nev;

static int even_parity_bit(uint8_t b) { return __builtin_popcount(b) & 1; }

/* The pulses of n octets, the first starting at t0 us, 13 bit periods apart. */
static void add_octets(uint64_t t0, const uint8_t *o, int n)
{
	for (int k = 0; k < n; k++) {
		uint64_t c = t0 + (uint64_t) k * 13u * 104u;
		int lv[11];
		lv[0] = 0;
		for (int i = 0; i < 8; i++) { lv[1 + i] = (o[k] >> i) & 1; }
		lv[9]  = even_parity_bit(o[k]);
		lv[10] = 1;
		for (int i = 0; i < 11; i++) {
			if (!lv[i]) { evs[nev++] = c + (uint64_t) i * 104u; }
		}
	}
}

static int cmp_u64(const void *a, const void *b)
{
	uint64_t x = *(const uint64_t *) a, y = *(const uint64_t *) b;
	return (x < y) ? -1 : (x > y);
}

/* Plays the queued pulses (35 us each) until `until`, polling frames. */
static void play(uint64_t until)
{
	int i = 0;
	uint64_t ends[64];
	int nends = 0;

	qsort(evs, (size_t) nev, sizeof evs[0], cmp_u64);
	while (t_us < until) {
		while ((i < nev) && (evs[i] <= t_us)) {
			rx_edge((uint16_t) evs[i], 0);
			ends[nends++] = evs[i] + 35u;
			i++;
		}
		for (int k = 0; k < nends; k++) {
			if (ends[k] <= t_us) {
				rx_edge((uint16_t) ends[k], 1);
				ends[k] = ends[--nends];
				k--;
			}
		}
		step();
		if ((t_us % 200u) == 0u) { poll_frames(); }
	}
	poll_frames();
	nev = 0;
}

/* --- Checks ----------------------------------------------------------------- */

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

/* PB14 pulses (stretches at the active level) in [a, b): how many, and how
 * many are not a full 35 us; a floating microsecond counts as stray too. */
static void tx_pulses(uint64_t a, uint64_t b, int *count, int *stray)
{
	*count = 0;
	*stray = 0;
	for (uint64_t t = a; t < b; t++) {
		if (tx_wave[t] == PB14_FLOAT) { (*stray)++; }
		if ((tx_wave[t] == PB14_ACTIVE) && (tx_wave[t - 1] != PB14_ACTIVE)) {
			uint64_t e = t;
			while ((e < b) && (tx_wave[e] == PB14_ACTIVE)) { e++; }
			(*count)++;
			if ((e - t) != 35u) { (*stray)++; }
		}
	}
}

/* 7: the bring-up and the idle line. Runs right after KNX_Test_SessionInit. */
static void test_polarity_idle(uint64_t init_end)
{
	int idle_wrong = 0;

	printf("KNX_TX idle %s, pulse %s: CC1P=%u, PB14 %s, %d HAL calls on PB14 during bring-up\n",
	       PB14_IDLE ? "high" : "low", PB14_ACTIVE ? "high" : "low",
	       (unsigned) ((sim_tim12.CCER & TIM_CCER_CC1P) != 0u),
	       (sim_pb14_mode == SIM_PIN_AF) ? "on TIM12_CH1" : "not on the timer", pb14_touches);
	CHECK(pb14_touches >= 3, "the bring-up parks PB14, sets the timer up and hands the pin over (%d calls)", pb14_touches);
	CHECK(pb14_touches_not_idle == 0, "PB14 at the idle level at every step of the bring-up (%d not)", pb14_touches_not_idle);
	CHECK(sim_pb14_mode == SIM_PIN_AF, "PB14 on the timer after the bring-up");
	CHECK(((sim_tim12.CCER & TIM_CCER_CC1E) != 0u)
	      && (((sim_tim12.CCER & TIM_CCER_CC1P) != 0u) == (KNX_TX_IDLE_HIGH != 0)),
	      "TIM12 CH1 on, CC1P %s", KNX_TX_IDLE_HIGH ? "set (idle high)" : "clear (idle low)");
	CHECK(((sim_gpio[1].ODR & GPIO_PIN_14) != 0u) == (PB14_IDLE != 0u),
	      "the GPIO output data behind the timer holds the idle level too");
	for (uint64_t t = 0; t < init_end; t++) {
		if (tx_wave[t] != PB14_IDLE) { idle_wrong++; }
	}
	CHECK(idle_wrong == 0, "PB14 idle for the whole first %llu us (%d us not)",
	      (unsigned long long) init_end, idle_wrong);
}

/* 7: over everything that ran. */
static void test_polarity_whole_run(void)
{
	printf("whole run: %u active stretches, %u not 35 us, %u us floating\n",
	       (unsigned) pb14_runs, (unsigned) pb14_bad_runs, (unsigned) pb14_float_us);
	CHECK(pb14_runs > 0u, "PB14 sent at all");
	CHECK(pb14_bad_runs == 0u, "every active stretch on PB14 a whole 35 us (%u not)", (unsigned) pb14_bad_runs);
	CHECK(pb14_float_us == 0u, "PB14 never floating (%u us)", (unsigned) pb14_float_us);
}

/* The telegram ...0029 sent on 2026-12-16: 1/2/3 <- DPT 9 0x1CE2. */
static const uint8_t TG[] = { 0xBC, 0xFF, 0xFA, 0x0A, 0x03, 0xE3, 0x00, 0x80, 0x1C, 0xE2, 0xD2 };
static const char   *TG_RAW = "n=11 raw BC.FF.FA.0A.03.E3.00.80.1C.E2.D2";

static void send_tg(void)
{
	uint8_t out[KNX_FRAME_MAX], idle = 0;
	(void) KNX_Test_SessionSendGroupWriteData(0xFFFAu, 0x0A03u, &TG[8], 2u, out, sizeof out, &idle);
}

static void test_tx_pulses(void)
{
	int want = 0;

	for (unsigned k = 0; k < sizeof TG; k++) {
		want += 1 + (8 - __builtin_popcount(TG[k])) + (even_parity_bit(TG[k]) ? 0 : 1);
	}
	for (latency = 1; latency <= 40; latency += 13) {
		uint64_t a = t_us;
		int c, s;
		send_tg();
		run_us(20000);
		tx_pulses(a, t_us, &c, &s);
		printf("TX, ISR %2d us late: %d pulses (want %d), %d not 35 us\n", latency, c, want, s);
		CHECK((c == want) && (s == 0), "TX with the ISR %d us late", latency);
		KNX_Test_SessionFrameReset();
		run_us(5000);
	}
	latency = 1;
}

static void test_frame_split(void)
{
	static const uint8_t echo[] = { 0x38, 0xFE, 0xF0, 0x00, 0x04, 0x84, 0x00, 0x00, 0xC3, 0x0E, 0x31, 0xC8 };
	static const uint8_t ack[]  = { 0xCC };
	static const uint8_t foreign[] = { 0xBC, 0x90, 0x0C, 0x3D, 0x04, 0xE3, 0x00, 0x80, 0x06, 0x22, 0xA1 };
	uint64_t t0 = t_us + 2000u;
	/* Acknowledge: 15 idle bits after the last character's stop bit. */
	uint64_t ack_t = t0 + 11u * 13u * 104u + 11u * 104u + 15u * 104u;

	KNX_Test_SessionFrameReset();
	nframes = 0;
	add_octets(t0, echo, (int) sizeof echo);
	add_octets(ack_t, ack, 1);
	add_octets(ack_t + 20000u, foreign, (int) sizeof foreign);
	play(t0 + 120000u);
	for (int i = 0; i < nframes; i++) { printf("split %d: %s\n", i, frames[i]); }
	CHECK(nframes == 3, "a misread frame, its acknowledge and the next frame: want 3 frames, got %d", nframes);
	CHECK((nframes > 0) && (strncmp(frames[0], "n=12 bad 38.FE", 14) == 0), "the misread frame alone");
	CHECK((nframes > 1) && (strcmp(frames[1], "n=1 bad CC") == 0), "the acknowledge alone");
	CHECK((nframes > 2) && (strcmp(frames[2], "n=11 raw BC.90.0C.3D.04.E3.00.80.06.22.A1") == 0),
	      "the next telegram whole, check octet passing");
}

static void test_good_frames(void)
{
	static const uint8_t a1[]  = { 0xBC, 0x90, 0x0C, 0x3D, 0x04, 0xE3, 0x00, 0x80, 0x06, 0x18, 0x9B };
	static const uint8_t ack[] = { 0xCC };
	uint64_t t0 = t_us + 2000u;
	uint64_t ack_t = t0 + 10u * 13u * 104u + 11u * 104u + 15u * 104u;

	KNX_Test_SessionFrameReset();
	nframes = 0;
	add_octets(t0, a1, (int) sizeof a1);
	add_octets(ack_t, ack, 1);
	/* The next frame 50 idle bits after the acknowledge. */
	add_octets(ack_t + 11u * 104u + 50u * 104u, a1, (int) sizeof a1);
	play(t0 + 100000u);
	for (int i = 0; i < nframes; i++) { printf("good %d: %s\n", i, frames[i]); }
	CHECK((nframes == 3) && (strncmp(frames[0], "n=11 raw", 8) == 0)
	      && (strcmp(frames[1], "n=1 bad CC") == 0) && (strncmp(frames[2], "n=11 raw", 8) == 0),
	      "frame, acknowledge, frame");
}

static void test_own_echo(void)
{
	loopback = 1;
	for (latency = 1; latency <= 20; latency += 6) {
		KNX_Test_SessionFrameReset();
		run_us(10000);
		poll_frames();
		nframes = 0;
		send_tg();
		for (int i = 0; i < 500; i++) { run_us(100); poll_frames(); }
		printf("echo, ISR %2d us late:", latency);
		for (int i = 0; i < nframes; i++) { printf(" [%s]", frames[i]); }
		printf("\n");
		CHECK((nframes == 1) && (strcmp(frames[0], TG_RAW) == 0), "own telegram back with the ISR %d us late", latency);
	}
	loopback = 0;
	latency = 1;
}

static void test_edges(void)
{
	knx_diag_edges_t r;

	loopback = 1;
	for (latency = 1; latency <= 30; latency += 29) {
		(void) KNX_Test_DiagEdges(2u, &r);
		printf("knx.edges, ISR %2d us late: shots=%u moved=%u edges=%u first_us=%d width_us=%d\n",
		       latency, (unsigned) r.shots, (unsigned) r.moved, (unsigned) r.edges,
		       (int) r.first_us, (int) r.width_us);
		CHECK((r.shots == 2u) && (r.moved == 2u) && (r.edges == 4u)
		      && (r.first_us == echo_delay) && (r.width_us == 35),
		      "knx.edges: one pulse per shot, echo %d us after it, 35 us wide (ISR %d us late)",
		      echo_delay, latency);
	}
	loopback = 0;
	latency = 1;
}

static void test_hist(void)
{
	knx_diag_hist_t r;

	loopback = 1;
	for (latency = 1; latency <= 25; latency += 12) {
		(void) KNX_Test_DiagHist(1u, &r);
		printf("knx.hist, ISR %2d us late: tx=%u rx=%u miss=%u w=%u/%u/%u d=%u/%u/%u\n", latency,
		       (unsigned) r.tx, (unsigned) r.rx, (unsigned) r.miss,
		       (unsigned) r.w_min, (unsigned) r.w_avg, (unsigned) r.w_max,
		       (unsigned) r.d_min, (unsigned) r.d_avg, (unsigned) r.d_max);
		CHECK((r.tx >= 200u) && (r.rx == r.tx) && (r.miss == 0u),
		      "knx.hist on a clean loop: every pulse heard, no miss (ISR %d us late)", latency);
		CHECK((r.w_min == 35u) && (r.w_max == 35u) && (r.w_hist[4] == r.tx),
		      "knx.hist widths all 35 us (ISR %d us late)", latency);
		CHECK((r.d_min == (uint32_t) echo_delay) && (r.d_max == (uint32_t) echo_delay)
		      && (r.d_hist[2] == r.tx),
		      "knx.hist delays all %d us, one per pulse (ISR %d us late)", echo_delay, latency);
	}
	loopback = 0;
	latency = 1;
}

static void test_delay_ignores_foreign(void)
{
	knx_session_stats_t st;

	KNX_Test_SessionStatsReset();
	loopback = 1;
	(void) KNX_Test_SessionSendChar(0xFFu);   /* start and parity: two pulses */
	run_us(3000);
	loopback = 0;
	/* 150 ms of somebody else's pulses, one every 60 us: two wraps of the
	 * 16-bit time base, so some land just after the stale stamp. */
	for (uint64_t t = t_us + 100u; t < t_us + 150000u; t += 60u) { evs[nev++] = t; }
	play(t_us + 151000u);
	KNX_Test_SessionStats(&st);
	printf("delay samples after 150 ms of foreign pulses: count=%u min=%u max=%u\n",
	       (unsigned) st.d_count, (unsigned) st.d_min, (unsigned) st.d_max);
	CHECK((st.d_count == 2u) && (st.d_max == (uint32_t) echo_delay),
	      "only the board's own two pulses give a delay (got %u samples)", (unsigned) st.d_count);
	KNX_Test_SessionStatsReset();
	KNX_Test_SessionFrameReset();
}

int main(void)
{
	sim_gpio[0].IDR = GPIO_PIN_10;   /* /KNX_RX idle high */
	sim_gpio[7].IDR = GPIO_PIN_12;   /* KNX_VCC_OK: bus powered */
	/* What the boot left (safe_outputs.c, T1-36): PB14 a GPIO output at idle. */
	if (PB14_IDLE) { sim_gpio[1].ODR |= GPIO_PIN_14; } else { sim_gpio[1].ODR &= ~GPIO_PIN_14; }
	sim_pb14_mode = SIM_PIN_OUTPUT;
	printf("T4-12: KNX_TX_IDLE_HIGH=%d%s\n", KNX_TX_IDLE_HIGH,
#if defined(KNX_TX_BLOCKING) && KNX_TX_BLOCKING
	       ", KNX_TX_BLOCKING=1"
#else
	       ""
#endif
	       );
	(void) KNX_Test_SessionInit();
	KNX_Test_SessionFrameReset();
	run_us(1000);
	test_polarity_idle(t_us);

	test_tx_pulses();
	test_frame_split();
	test_good_frames();
	test_own_echo();
	test_edges();
	test_hist();
	test_delay_ignores_foreign();
	test_polarity_whole_run();

	printf(fails ? "T4-12 FAILED (%d)\n" : "T4-12 PASS\n", fails);
	return fails != 0;
}
