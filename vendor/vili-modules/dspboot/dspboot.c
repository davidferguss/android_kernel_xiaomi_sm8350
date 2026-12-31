// SPDX-License-Identifier: GPL-2.0
/*
 * The files 5.4's DSP loaders had, on top of remoteproc, for vili's 5.4 era
 * vendor on 6.12: writing 1 to /sys/kernel/boot_{adsp,cdsp,slpi}/boot starts
 * the processor once its firmware can be read. The paths and names are the
 * ones the vendor's init scripts and SELinux policy know. A crashed processor
 * is restarted instead of taking the phone down. The modem isn't here on
 * purpose.
 */
#include <linux/kobject.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/remoteproc.h>
#include <linux/sysfs.h>
#include <linux/workqueue.h>

#define RETRY		(2 * HZ)
#define MAX_TRIES	30

struct dsp {
	const char *name;
	const char *dir;
	const char *compat;
	struct rproc *rproc;
	struct kobject *kobj;
	struct delayed_work work;
	int tries;
	bool wanted;
};

static struct dsp dsps[] = {
	{ .name = "adsp", .dir = "boot_adsp", .compat = "qcom,lahaina-adsp-pas" },
	{ .name = "cdsp", .dir = "boot_cdsp", .compat = "qcom,lahaina-cdsp-pas" },
	{ .name = "slpi", .dir = "boot_slpi", .compat = "qcom,lahaina-slpi-pas" },
};

static bool dsp_find(struct dsp *d)
{
	struct device_node *np;

	if (d->rproc)
		return true;
	np = of_find_compatible_node(NULL, NULL, d->compat);
	if (!np)
		return false;
	d->rproc = rproc_get_by_phandle(np->phandle);
	of_node_put(np);
	if (d->rproc)
		d->rproc->recovery_disabled = false;
	return d->rproc;
}

static void dsp_work(struct work_struct *work)
{
	struct dsp *d = container_of(to_delayed_work(work), struct dsp, work);
	int ret = -EPROBE_DEFER;

	if (dsp_find(d))
		ret = d->rproc->state == RPROC_RUNNING ? 0 : rproc_boot(d->rproc);
	if (!ret) {
		pr_info("dspboot: %s running\n", d->name);
		return;
	}
	if (++d->tries < MAX_TRIES)
		schedule_delayed_work(&d->work, RETRY);
	else
		pr_err("dspboot: %s didn't start: %d\n", d->name, ret);
}

static void dsp_start(struct dsp *d)
{
	if (d->wanted)
		return;
	d->wanted = true;
	schedule_delayed_work(&d->work, 0);
}

static ssize_t boot_store(struct kobject *kobj, struct kobj_attribute *attr,
			  const char *buf, size_t count)
{
	bool on;
	int i;

	if (kstrtobool(buf, &on))
		return -EINVAL;
	for (i = 0; on && i < ARRAY_SIZE(dsps); i++) {
		/* boot_cdsp has no label of its own in the policy, so it may be denied */
		if (dsps[i].kobj == kobj || (kobj == dsps[0].kobj && i == 1))
			dsp_start(&dsps[i]);
	}
	return count;
}
static struct kobj_attribute boot_attr = __ATTR_WO(boot);

/* restarting on demand isn't supported; the file is there for its owner to be set */
static ssize_t ssr_store(struct kobject *kobj, struct kobj_attribute *attr,
			 const char *buf, size_t count)
{
	return -EOPNOTSUPP;
}
static struct kobj_attribute ssr_attr = __ATTR_WO(ssr);

static struct attribute *dsp_attrs[] = { &boot_attr.attr, &ssr_attr.attr, NULL };
static const struct attribute_group dsp_group = { .attrs = dsp_attrs };

static int __init dspboot_init(void)
{
	int i, ret;

	for (i = 0; i < ARRAY_SIZE(dsps); i++) {
		struct dsp *d = &dsps[i];

		INIT_DELAYED_WORK(&d->work, dsp_work);
		dsp_find(d);
		d->kobj = kobject_create_and_add(d->dir, kernel_kobj);
		ret = d->kobj ? sysfs_create_group(d->kobj, &dsp_group) : -ENOMEM;
		if (ret)
			pr_err("dspboot: %s: %d\n", d->dir, ret);
	}
	return 0;
}
module_init(dspboot_init);
MODULE_DESCRIPTION("5.4 DSP loader files on top of remoteproc");
MODULE_LICENSE("GPL");
