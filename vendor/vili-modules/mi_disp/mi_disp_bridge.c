// SPDX-License-Identifier: GPL-2.0-only
/*
 * Xiaomi's display notifier (mi_disp_notifier) on top of the 6.12 panel event
 * notifier, for vili's 5.4 touch and fingerprint drivers. The 6.12 display
 * driver sends its events per drm_panel, so it follows whichever of the two
 * panels in "qcom,display-panels" is fitted.
 */
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/workqueue.h>
#include <drm/drm_panel.h>
#include <drm/mi_disp_notifier.h>
#include <linux/soc/qcom/panel_event_notifier.h>

static BLOCKING_NOTIFIER_HEAD(mi_disp_chain);

int mi_disp_register_client(struct notifier_block *nb)
{
	return blocking_notifier_chain_register(&mi_disp_chain, nb);
}
EXPORT_SYMBOL_GPL(mi_disp_register_client);

int mi_disp_unregister_client(struct notifier_block *nb)
{
	return blocking_notifier_chain_unregister(&mi_disp_chain, nb);
}
EXPORT_SYMBOL_GPL(mi_disp_unregister_client);

int mi_disp_notifier_call_chain(unsigned long val, void *v)
{
	return blocking_notifier_call_chain(&mi_disp_chain, val, v);
}
EXPORT_SYMBOL_GPL(mi_disp_notifier_call_chain);

struct mi_disp_bridge {
	struct device *dev;
	void *cookie;
	struct delayed_work find_panel;
	int tries;
};

static void mi_disp_bridge_event(enum panel_event_notifier_tag tag,
				 struct panel_event_notification *n, void *data)
{
	struct mi_disp_notifier evdata = { .disp_id = MI_DISPLAY_PRIMARY };
	unsigned long event;
	int blank, fps;

	switch (n->notif_type) {
	case DRM_PANEL_EVENT_UNBLANK:
		blank = MI_DISP_DPMS_ON;
		break;
	case DRM_PANEL_EVENT_BLANK:
		blank = MI_DISP_DPMS_POWERDOWN;
		break;
	case DRM_PANEL_EVENT_BLANK_LP:
		blank = MI_DISP_DPMS_LP1;
		break;
	case DRM_PANEL_EVENT_FPS_CHANGE:
		fps = n->notif_data.new_fps;
		evdata.data = &fps;
		mi_disp_notifier_call_chain(MI_DISP_FPS_CHANGE_EVENT, &evdata);
		return;
	default:
		return;
	}
	evdata.data = &blank;
	event = n->notif_data.early_trigger ? MI_DISP_DPMS_EARLY_EVENT : MI_DISP_DPMS_EVENT;
	mi_disp_notifier_call_chain(event, &evdata);
}

static void mi_disp_bridge_find_panel(struct work_struct *work)
{
	struct mi_disp_bridge *b = container_of(work, struct mi_disp_bridge, find_panel.work);
	struct device_node *np;
	struct drm_panel *panel;
	int i, n = of_count_phandle_with_args(b->dev->of_node, "qcom,display-panels", NULL);

	for (i = 0; i < n; i++) {
		np = of_parse_phandle(b->dev->of_node, "qcom,display-panels", i);
		panel = of_drm_find_panel(np);
		of_node_put(np);
		if (IS_ERR(panel))
			continue;
		b->cookie = panel_event_notifier_register(PANEL_EVENT_NOTIFICATION_PRIMARY,
				PANEL_EVENT_NOTIFIER_CLIENT_PRIMARY_TOUCH, panel,
				mi_disp_bridge_event, b);
		if (IS_ERR_OR_NULL(b->cookie)) {
			dev_err(b->dev, "panel notifier: %ld\n", PTR_ERR(b->cookie));
			b->cookie = NULL;
		}
		return;
	}
	if (++b->tries < 60)
		schedule_delayed_work(&b->find_panel, HZ / 2);
	else
		dev_err(b->dev, "no panel after 30 s\n");
}

static int mi_disp_bridge_probe(struct platform_device *pdev)
{
	struct mi_disp_bridge *b = devm_kzalloc(&pdev->dev, sizeof(*b), GFP_KERNEL);

	if (!b)
		return -ENOMEM;
	b->dev = &pdev->dev;
	INIT_DELAYED_WORK(&b->find_panel, mi_disp_bridge_find_panel);
	platform_set_drvdata(pdev, b);
	schedule_delayed_work(&b->find_panel, 0);
	return 0;
}

static void mi_disp_bridge_remove(struct platform_device *pdev)
{
	struct mi_disp_bridge *b = platform_get_drvdata(pdev);

	cancel_delayed_work_sync(&b->find_panel);
	if (b->cookie)
		panel_event_notifier_unregister(b->cookie);
}

static const struct of_device_id mi_disp_bridge_of_match[] = {
	{ .compatible = "xiaomi,mi-disp-bridge" },
	{ }
};
MODULE_DEVICE_TABLE(of, mi_disp_bridge_of_match);

static struct platform_driver mi_disp_bridge_driver = {
	.probe = mi_disp_bridge_probe,
	.remove = mi_disp_bridge_remove,
	.driver = {
		.name = "mi_disp_bridge",
		.of_match_table = mi_disp_bridge_of_match,
	},
};
module_platform_driver(mi_disp_bridge_driver);

MODULE_DESCRIPTION("Xiaomi display notifier bridge");
MODULE_LICENSE("GPL");
