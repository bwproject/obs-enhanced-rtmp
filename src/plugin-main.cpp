/*
 * ProjectBW Enhanced RTMP for OBS Studio
 * Copyright (C) 2026 ProjectBW
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */

#include <obs-module.h>

#include "restreamer-dock.hpp"

#include <string>

#ifndef PLUGIN_VERSION
#define PLUGIN_VERSION "0.2.0"
#endif

namespace {

constexpr const char *SERVICE_ID = "bw_restreamer";
constexpr const char *DEFAULT_CONFIG_URL = "http://127.0.0.1:8080/api/v1/rtmp/enhanced/config";

struct RestreamerService {
    std::string server;
    std::string key;
    std::string configuration_url;
};

const char *service_name(void *)
{
    return "ProjectBW Restreamer (Enhanced RTMP)";
}

void read_settings(RestreamerService *service, obs_data_t *settings)
{
    service->server = obs_data_get_string(settings, "server");
    service->key = obs_data_get_string(settings, "key");
    service->configuration_url = obs_data_get_string(settings, "multitrack_video_configuration_url");
}

void *service_create(obs_data_t *settings, obs_service_t *)
{
    auto *service = new RestreamerService();
    read_settings(service, settings);
    return service;
}

void service_destroy(void *data)
{
    delete static_cast<RestreamerService *>(data);
}

void service_update(void *data, obs_data_t *settings)
{
    if (data)
        read_settings(static_cast<RestreamerService *>(data), settings);
}

void service_defaults(obs_data_t *settings)
{
    obs_data_set_default_string(settings, "server", "auto");
    obs_data_set_default_string(settings, "key", "");
    obs_data_set_string(settings, "multitrack_video_configuration_url", DEFAULT_CONFIG_URL);
    obs_data_set_default_string(settings, "multitrack_video_name", "Restreamer Enhanced Broadcasting");
}

obs_properties_t *service_properties(void *)
{
    obs_properties_t *properties = obs_properties_create();

    obs_properties_add_text(properties, "server", "RTMP ingest URL (auto or custom URL)", OBS_TEXT_DEFAULT);
    obs_properties_add_text(properties, "key", "Stream key", OBS_TEXT_PASSWORD);
    obs_properties_add_text(properties, "multitrack_video_configuration_url",
                            "Enhanced Broadcasting configuration API", OBS_TEXT_DEFAULT);

    return properties;
}

const char *service_url(void *data)
{
    if (!data)
        return "";

    const auto *service = static_cast<RestreamerService *>(data);
    if (service->server.rfind("auto", 0) == 0)
        return "rtmp://127.0.0.1:1935/live";

    return service->server.c_str();
}

const char *service_key(void *data)
{
    return data ? static_cast<RestreamerService *>(data)->key.c_str() : "";
}

const char *service_protocol(void *)
{
    return "RTMP";
}

const char *service_output_type(void *)
{
    return "rtmp_output";
}

const char *service_connect_info(void *data, uint32_t type)
{
    if (!data)
        return "";

    auto *service = static_cast<RestreamerService *>(data);
    switch (type) {
    case OBS_SERVICE_CONNECT_INFO_SERVER_URL:
        if (service->server.rfind("auto", 0) == 0)
            return "rtmp://127.0.0.1:1935/live";
        return service->server.c_str();
    case OBS_SERVICE_CONNECT_INFO_STREAM_KEY:
        return service->key.c_str();
    default:
        return "";
    }
}

bool service_can_connect(void *data)
{
    if (!data)
        return false;

    const auto *service = static_cast<RestreamerService *>(data);
    return !service->server.empty() && !service->key.empty();
}

} // namespace

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("bw-enhanced-rtmp", "en-US")

bool obs_module_load(void)
{
    obs_service_info info = {};
    info.id = SERVICE_ID;
    info.get_name = service_name;
    info.create = service_create;
    info.destroy = service_destroy;
    info.update = service_update;
    info.get_defaults = service_defaults;
    info.get_properties = service_properties;
    info.get_url = service_url;
    info.get_key = service_key;
    info.get_protocol = service_protocol;
    info.get_output_type = service_output_type;
    info.get_connect_info = service_connect_info;
    info.can_try_to_connect = service_can_connect;

    obs_register_service(&info);

#ifdef PROJECTBW_DOCK_ENABLED
    projectbw_register_dock();
#endif

    blog(LOG_INFO, "ProjectBW Restreamer Enhanced RTMP service registered (version %s). "
                   "The Restreamer configuration API must be available to start multitrack output.",
            PLUGIN_VERSION);
    return true;
}

void obs_module_unload(void)
{
#ifdef PROJECTBW_DOCK_ENABLED
    projectbw_unregister_dock();
#endif
    blog(LOG_INFO, "ProjectBW Restreamer Enhanced RTMP service unloaded");
}
