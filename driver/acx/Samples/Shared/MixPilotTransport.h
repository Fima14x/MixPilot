/*++
Copyright (c) Microsoft Corporation. All rights reserved.
MixPilot transport additions are original modifications. See the parent
driver/acx/LICENSE-MICROSOFT-MS-PL.txt for the upstream sample license.
--*/
#pragma once

#include <ntddk.h>

#define MIXPILOT_MIX_RING_CAPACITY_FRAMES 48000u
#define MIXPILOT_MIX_PACKET_VERSION 1u
#define MIXPILOT_MIX_PACKET_MAX_FRAMES 512u

#define IOCTL_MIXPILOT_WRITE_MIX \
    CTL_CODE(FILE_DEVICE_UNKNOWN, 0x800, METHOD_BUFFERED, FILE_WRITE_DATA)

static const GUID GUID_DEVINTERFACE_MIXPILOT_TRANSPORT =
{ 0x2efd91d0, 0xb0f4, 0x4b68, { 0xa7, 0xea, 0xc6, 0xf6, 0xc8, 0xf6, 0xa5, 0x02 } };

typedef struct _MIXPILOT_MIX_PACKET {
    ULONG Version;
    ULONG FrameCount;
    SHORT Samples[MIXPILOT_MIX_PACKET_MAX_FRAMES * 2];
} MIXPILOT_MIX_PACKET, *PMIXPILOT_MIX_PACKET;

typedef struct _MIXPILOT_MIX_RING {
    DECLSPEC_ALIGN(8) volatile LONG64 WriteFrame;
    DECLSPEC_ALIGN(8) volatile LONG64 ReadFrame;
    DECLSPEC_ALIGN(8) volatile LONG64 DroppedFrames;
    volatile LONG Active;
    SHORT Samples[MIXPILOT_MIX_RING_CAPACITY_FRAMES * 2];
} MIXPILOT_MIX_RING, *PMIXPILOT_MIX_RING;

extern MIXPILOT_MIX_RING g_MixPilotMixRing;

__forceinline VOID MixPilotMixRingSetActive(_In_ BOOLEAN Active)
{
    if (Active)
    {
        const LONG64 write = InterlockedCompareExchange64(&g_MixPilotMixRing.WriteFrame, 0, 0);
        InterlockedExchange64(&g_MixPilotMixRing.ReadFrame, write);
        InterlockedExchange(&g_MixPilotMixRing.Active, 1);
    }
    else
    {
        InterlockedExchange(&g_MixPilotMixRing.Active, 0);
    }
}

__forceinline ULONG MixPilotMixRingWrite(
    _In_reads_(FrameCount * 2) const SHORT* Samples,
    _In_ ULONG FrameCount)
{
    if (Samples == nullptr || FrameCount == 0 ||
        InterlockedCompareExchange(&g_MixPilotMixRing.Active, 0, 0) == 0)
        return 0;

    ULONG accepted = 0;
    for (ULONG frame = 0; frame < FrameCount; ++frame)
    {
        const LONG64 write = InterlockedCompareExchange64(&g_MixPilotMixRing.WriteFrame, 0, 0);
        const LONG64 read = InterlockedCompareExchange64(&g_MixPilotMixRing.ReadFrame, 0, 0);
        if (write - read >= MIXPILOT_MIX_RING_CAPACITY_FRAMES)
        {
            InterlockedIncrement64(&g_MixPilotMixRing.DroppedFrames);
            continue;
        }

        const ULONG index = static_cast<ULONG>(write % MIXPILOT_MIX_RING_CAPACITY_FRAMES) * 2;
        g_MixPilotMixRing.Samples[index] = Samples[frame * 2];
        g_MixPilotMixRing.Samples[index + 1] = Samples[frame * 2 + 1];
        InterlockedExchange64(&g_MixPilotMixRing.WriteFrame, write + 1);
        ++accepted;
    }
    return accepted;
}

__forceinline ULONG MixPilotMixRingRead(
    _Out_writes_bytes_(FrameCount * 4) SHORT* Destination,
    _In_ ULONG FrameCount)
{
    if (Destination == nullptr || FrameCount == 0)
        return 0;

    ULONG copied = 0;
    if (InterlockedCompareExchange(&g_MixPilotMixRing.Active, 0, 0) != 0)
    {
        const LONG64 read = InterlockedCompareExchange64(&g_MixPilotMixRing.ReadFrame, 0, 0);
        const LONG64 write = InterlockedCompareExchange64(&g_MixPilotMixRing.WriteFrame, 0, 0);
        const LONG64 available = write > read ? write - read : 0;
        copied = static_cast<ULONG>((available < FrameCount) ? available : FrameCount);

        for (ULONG frame = 0; frame < copied; ++frame)
        {
            const ULONG index = static_cast<ULONG>((read + frame) % MIXPILOT_MIX_RING_CAPACITY_FRAMES) * 2;
            Destination[frame * 2] = g_MixPilotMixRing.Samples[index];
            Destination[frame * 2 + 1] = g_MixPilotMixRing.Samples[index + 1];
        }
        InterlockedExchange64(&g_MixPilotMixRing.ReadFrame, read + copied);
    }

    if (copied < FrameCount)
        RtlZeroMemory(Destination + copied * 2, (FrameCount - copied) * 4);
    return copied;
}
