/*
 *  miniSEED, the records of seismometers, read and drawn - called by dec_mseed.c. No
 *  dependency on GPAC or emscripten: it also builds natively.
 *
 *  Copyright (c) 2026 Bevara Technologies, LLC
 *
 *  This library is free software; you can redistribute it and/or modify it under
 *  the terms of the GNU Lesser General Public License as published by the Free
 *  Software Foundation; either version 2.1 of the License, or (at your option) any
 *  later version. It comes without any warranty. See the file LICENCE.
 */

#ifndef _MSEED_H_
#define _MSEED_H_

#include <stddef.h>
#include <stdint.h>

#define MSEED_OK             0
#define MSEED_ERR_MEMORY    -1
#define MSEED_ERR_BITSTREAM -2
#define MSEED_ERR_EMPTY     -3 /* no record with samples that are read */

typedef struct
{
	size_t size;            /* of the whole record */
	const uint8_t *data;    /* the samples */
	size_t data_size;
	char id[64];            /* network, station, location and channel */
	double start;           /* seconds since 1970 */
	double rate;            /* samples in a second */
	uint32_t count;
	int encoding, big;
} Record;

/* The record at p, versions 2 and 3. 0 when there is none. */
int mseed_record(const uint8_t *p, size_t left, Record *r);
/* How many samples are written to out, which has room for r->count */
uint32_t mseed_samples(const Record *r, double *out);

/* rgb is to be given to free() */
int mseed_draw(const uint8_t *data, size_t size, unsigned char **rgb, unsigned int *width, unsigned int *height);

#endif
