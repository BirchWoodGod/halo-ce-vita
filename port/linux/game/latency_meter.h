/*
LATENCY_METER.H

The ping meter of a network game, and the network info under it
(latency_meter.c).
*/

#ifndef __LATENCY_METER_H
#define __LATENCY_METER_H

/* draws the meter over the whole screen, when display.ping_meter is on and a
network game is being played (interface.c's full screen overlays) */
void latency_meter_draw(
	void);

/* (network_distributed.c) a client heard a datagram from its host carrying
this tick: the network info's loss (display.net_info) */
void latency_meter_host_tick(
	long game_time);

#endif // __LATENCY_METER_H
