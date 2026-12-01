/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Copyright (C) 2026 Wiktor Bryk <contact@itsvic.dev> */
/* Cosmo Communicator (MT6771) changes: Copyright (C) 2026 Zepa Yang */

#include <string.h>
#include <gmodule.h>

#define _LIBMM_INSIDE_MM
#include <libmm-glib.h>

#include "mm-plugin-common.h"
#include "mm-broadband-modem-mtk-ccci.h"

#define MM_TYPE_PLUGIN_MTK_CCCI mm_plugin_mtk_ccci_get_type ()
MM_DEFINE_PLUGIN (MTK_CCCI, mtk_ccci, MtkCcci)

static MMBaseModem *
create_modem (MMPlugin     *self,
              const gchar  *uid,
              const gchar  *physdev,
              const gchar **drivers,
              guint16       vendor,
              guint16       product,
              guint16       subsystem_vendor,
              guint16       subsystem_device,
              GList        *probes,
              GError      **error)
{
    return MM_BASE_MODEM (mm_broadband_modem_mtk_ccci_new (uid,
                                                           physdev,
                                                           drivers,
                                                           mm_plugin_get_name (self),
                                                           vendor,
                                                           product));
}

MM_PLUGIN_NAMED_CREATOR_SCOPE MMPlugin *
mm_plugin_create_mtk_ccci (void)
{
    static const gchar *subsystems[] = { "wwan", "net", NULL };
    static const gchar *drivers[] = { "cosmo-md1", "mt6739-ccci", NULL };

    return MM_PLUGIN (
        g_object_new (MM_TYPE_PLUGIN_MTK_CCCI,
                      MM_PLUGIN_NAME,               MM_MODULE_NAME,
                      MM_PLUGIN_ALLOWED_SUBSYSTEMS, subsystems,
                      MM_PLUGIN_ALLOWED_DRIVERS,    drivers,
                      MM_PLUGIN_ALLOWED_AT,         TRUE,
                      NULL));
}

static void
mm_plugin_mtk_ccci_init (MMPluginMtkCcci *self)
{
}

static void
mm_plugin_mtk_ccci_class_init (MMPluginMtkCcciClass *klass)
{
    MMPluginClass *plugin_class = MM_PLUGIN_CLASS (klass);

    plugin_class->create_modem = create_modem;
}
