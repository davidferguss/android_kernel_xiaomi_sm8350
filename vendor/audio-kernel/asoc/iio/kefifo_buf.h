/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __KEFIFO_BUF_H__
#define __KEFIFO_BUF_H__

struct iio_buffer;

struct iio_buffer *iio_kefifo_allocate(void);
void iio_kefifo_free(struct iio_buffer *r);

#endif /* __KEFIFO_BUF_H__ */
