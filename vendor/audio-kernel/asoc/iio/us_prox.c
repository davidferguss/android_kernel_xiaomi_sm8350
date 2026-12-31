// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2018 XiaoMi, Inc.
 *
 * Ultrasound proximity result exposed as the "distance" IIO device.
 *
 * Reworked for 6.12: samples are pushed from the ADSP callback and no trigger
 * ever fires, so the device uses a plain software buffer. A triggered buffer
 * cannot be enabled any more without a poll handler. The scan layout and the
 * values (0 = nothing near, 5 = something near) are the ones used on 5.4.
 */

#include <linux/device.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <linux/timekeeping.h>
#include <linux/types.h>
#include <linux/iio/iio.h>
#include <linux/iio/sysfs.h>
#include <linux/iio/buffer.h>
#include <linux/iio/buffer_impl.h>
#include <dsp/apr_mius.h>
#include "kefifo_buf.h"

#define US_PROX_IIO_NAME	"distance"
#define US_PROX_FAR		0
#define US_PROX_NEAR		5

struct us_prox_data {
	struct platform_device	*pdev;
	struct iio_dev		*prox_idev;
	struct iio_buffer	*buffer;
	int			raw_data;
};

/* One scan: u16 value, padding, s64 timestamp (16 bytes). */
struct us_prox_el_data {
	u16 data1;
	u16 data2;
	s64 timestamp __aligned(8);
};

static struct us_prox_data *g_us_prox;

static const struct iio_chan_spec us_proximity_channels[] = {
	{
		.type = IIO_PROXIMITY,
		.info_mask_separate = BIT(IIO_CHAN_INFO_RAW),
		.scan_index = 0,
		.scan_type = {
			.sign = 'u',
			.realbits = 16,
			.storagebits = 16,
			.endianness = IIO_LE,
		},
	},
	IIO_CHAN_SOFT_TIMESTAMP(2),
};

int us_afe_callback(int data)
{
	struct us_prox_data *us_prox = smp_load_acquire(&g_us_prox);
	struct us_prox_el_data el_data;
	int ret;

	BUILD_BUG_ON(sizeof(el_data) != 16);

	pr_info("%s: data = %d\n", __func__, data);
	if (!us_prox)
		return 0;

	memset(&el_data, 0, sizeof(el_data));
	el_data.data1 = data ? US_PROX_NEAR : US_PROX_FAR;
	el_data.timestamp = ktime_get_real_ns();
	WRITE_ONCE(us_prox->raw_data, el_data.data1);

	ret = iio_push_to_buffers(us_prox->prox_idev, &el_data);
	if (ret < 0)
		pr_err("%s: failed to push us prox data to buffer, err=%d\n",
			__func__, ret);

	return 0;
}
EXPORT_SYMBOL(us_afe_callback);

static ssize_t dump_output_show(struct device *dev,
				struct device_attribute *attr, char *buf)
{
	struct us_prox_data **priv = iio_priv(dev_to_iio_dev(dev));

	return sysfs_emit(buf, "%d\n", READ_ONCE((*priv)->raw_data));
}
static DEVICE_ATTR_RO(dump_output);

static struct attribute *us_prox_attributes[] = {
	&dev_attr_dump_output.attr,
	NULL,
};

static const struct attribute_group us_prox_attribute_group = {
	.attrs = us_prox_attributes,
};

static int us_proximity_read_raw(struct iio_dev *indio_dev,
				 struct iio_chan_spec const *chan,
				 int *val, int *val2, long mask)
{
	struct us_prox_data **priv = iio_priv(indio_dev);

	if (mask != IIO_CHAN_INFO_RAW)
		return -EINVAL;

	*val = READ_ONCE((*priv)->raw_data);
	return IIO_VAL_INT;
}

static const struct iio_info us_proximity_info = {
	.read_raw = us_proximity_read_raw,
	.attrs = &us_prox_attribute_group,
};

static int us_prox_probe(struct platform_device *pdev)
{
	struct us_prox_data *us_prox, **priv;
	struct iio_dev *idev;
	int ret;

	us_prox = kzalloc(sizeof(*us_prox), GFP_KERNEL);
	if (!us_prox)
		return -ENOMEM;

	idev = iio_device_alloc(&pdev->dev, sizeof(*priv));
	if (!idev) {
		ret = -ENOMEM;
		goto free_data;
	}

	us_prox->pdev = pdev;
	us_prox->prox_idev = idev;
	priv = iio_priv(idev);
	*priv = us_prox;

	idev->name = US_PROX_IIO_NAME;
	idev->channels = us_proximity_channels;
	idev->num_channels = ARRAY_SIZE(us_proximity_channels);
	idev->info = &us_proximity_info;
	idev->modes = INDIO_DIRECT_MODE | INDIO_BUFFER_SOFTWARE;

	us_prox->buffer = iio_kefifo_allocate();
	if (!us_prox->buffer) {
		ret = -ENOMEM;
		goto free_idev;
	}

	ret = iio_device_attach_buffer(idev, us_prox->buffer);
	if (ret)
		goto free_buffer;

	ret = iio_device_register(idev);
	if (ret) {
		dev_err(&pdev->dev, "Proximity IIO register fail %d\n", ret);
		goto free_buffer;
	}

	platform_set_drvdata(pdev, us_prox);
	smp_store_release(&g_us_prox, us_prox);

	return 0;

free_buffer:
	iio_kefifo_free(us_prox->buffer);
free_idev:
	iio_device_free(idev);
free_data:
	kfree(us_prox);
	return ret;
}

static void us_prox_remove(struct platform_device *pdev)
{
	struct us_prox_data *us_prox = platform_get_drvdata(pdev);

	WRITE_ONCE(g_us_prox, NULL);
	iio_device_unregister(us_prox->prox_idev);
	iio_kefifo_free(us_prox->buffer);
	iio_device_free(us_prox->prox_idev);
	kfree(us_prox);
}

static struct platform_driver us_prox_driver = {
	.probe		= us_prox_probe,
	.remove		= us_prox_remove,
	.driver		= {
		.name	= "us_prox",
	},
};

static struct platform_device *us_prox_dev;

static int __init us_prox_init(void)
{
	int ret;

	ret = platform_driver_register(&us_prox_driver);
	if (ret)
		return ret;

	/* id 0: the sepolicy of the ROM labels /sys/devices/platform/us_prox.0 */
	us_prox_dev = platform_device_register_simple("us_prox", 0, NULL, 0);
	if (IS_ERR(us_prox_dev)) {
		platform_driver_unregister(&us_prox_driver);
		return PTR_ERR(us_prox_dev);
	}

	return 0;
}
module_init(us_prox_init);

static void __exit us_prox_exit(void)
{
	platform_device_unregister(us_prox_dev);
	platform_driver_unregister(&us_prox_driver);
}
module_exit(us_prox_exit);

MODULE_AUTHOR("xiaomi");
MODULE_DESCRIPTION("Ultrasound IIO driver");
MODULE_LICENSE("GPL");
