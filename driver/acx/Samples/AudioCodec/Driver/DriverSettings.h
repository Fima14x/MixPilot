/*++
Copyright (c) Microsoft Corporation. All rights reserved.
Derived for MixPilot. See LICENSE-MICROSOFT-MS-PL.txt.
--*/

#pragma once

// Five independent render circuit identities. These are MixPilot-specific
// identifiers; do not reuse the sample AudioCodec component GUIDs.
DEFINE_GUID(MIXPILOT_GAME_COMPONENT_GUID,  0x6c0c7cc7, 0x1497, 0x4a98, 0x91, 0xd8, 0x8a, 0x3b, 0x4d, 0x18, 0xa1, 0x01);
DEFINE_GUID(MIXPILOT_CHAT_COMPONENT_GUID,  0x6c0c7cc7, 0x1497, 0x4a98, 0x91, 0xd8, 0x8a, 0x3b, 0x4d, 0x18, 0xa1, 0x02);
DEFINE_GUID(MIXPILOT_MEDIA_COMPONENT_GUID, 0x6c0c7cc7, 0x1497, 0x4a98, 0x91, 0xd8, 0x8a, 0x3b, 0x4d, 0x18, 0xa1, 0x03);
DEFINE_GUID(MIXPILOT_AUX1_COMPONENT_GUID,  0x6c0c7cc7, 0x1497, 0x4a98, 0x91, 0xd8, 0x8a, 0x3b, 0x4d, 0x18, 0xa1, 0x04);
DEFINE_GUID(MIXPILOT_AUX2_COMPONENT_GUID,  0x6c0c7cc7, 0x1497, 0x4a98, 0x91, 0xd8, 0x8a, 0x3b, 0x4d, 0x18, 0xa1, 0x05);

DEFINE_GUID(SYSTEM_CONTAINER_GUID, 0x00000000, 0x0000, 0x0000, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF);
DEFINE_GUID(DEVICE_CONTAINER_GUID, 0x00000000, 0x0000, 0x0000, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF);

#define DRIVER_TAG (ULONG) 'pMiM'
#define IDLE_TIMEOUT_MSEC (ULONG) 10000

DECLARE_CONST_UNICODE_STRING(gameCircuitName,  L"MixPilotGame0");
DECLARE_CONST_UNICODE_STRING(chatCircuitName,  L"MixPilotChat0");
DECLARE_CONST_UNICODE_STRING(mediaCircuitName, L"MixPilotMedia0");
DECLARE_CONST_UNICODE_STRING(aux1CircuitName,  L"MixPilotAux10");
DECLARE_CONST_UNICODE_STRING(aux2CircuitName,  L"MixPilotAux20");

static const GUID* const g_MixPilotRenderComponentGuids[MIXPILOT_RENDER_CIRCUIT_COUNT] = {
    &MIXPILOT_GAME_COMPONENT_GUID,
    &MIXPILOT_CHAT_COMPONENT_GUID,
    &MIXPILOT_MEDIA_COMPONENT_GUID,
    &MIXPILOT_AUX1_COMPONENT_GUID,
    &MIXPILOT_AUX2_COMPONENT_GUID
};

static const UNICODE_STRING* const g_MixPilotRenderCircuitNames[MIXPILOT_RENDER_CIRCUIT_COUNT] = {
    &gameCircuitName,
    &chatCircuitName,
    &mediaCircuitName,
    &aux1CircuitName,
    &aux2CircuitName
};
