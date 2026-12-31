/*++
Copyright (c) Microsoft Corporation. All rights reserved.
Derived for MixPilot. See LICENSE-MICROSOFT-MS-PL.txt.
--*/

#pragma once

// Capture helper pin identity retained from the ACX sample.
DEFINE_GUID(CODEC_CAPTURE_COMPONENT_GUID, 0xc3ee9ec6, 0x8e8c, 0x49e9, 0xaf, 0x4b, 0xa7, 0xfc, 0x28, 0xe9, 0xd2, 0xe7);
// MixPilot-specific capture circuit identity.
DEFINE_GUID(MIXPILOT_MIX_COMPONENT_GUID, 0x6c0c7cc7, 0x1497, 0x4a98, 0x91, 0xd8, 0x8a, 0x3b, 0x4d, 0x18, 0xa1, 0x06);
DEFINE_GUID(MIC_CUSTOM_NAME, 0xd5649dc4, 0x2fa2, 0x418b, 0xb2, 0x78, 0x39, 0x07, 0x64, 0x6b, 0x03, 0x0e);
DEFINE_GUID(CODEC_RENDER_COMPONENT_GUID, 0xd03deb75, 0xe5b2, 0x45f7, 0x91, 0xfa, 0xf7, 0xae, 0x42, 0xdd, 0x0f, 0xe0);

DECLARE_CONST_UNICODE_STRING(captureCircuitName, L"MixPilotMix0");
DECLARE_CONST_UNICODE_STRING(renderCircuitName, L"Speaker0");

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
