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
    volatile LONG Active;  // 0 = idle, -1 = transition, 1 = active
    volatile LONG Writers; // IOCTL writers currently inside the ring operation
    volatile LONG Readers; // ACX packet callbacks currently inside the ring operation
    SHORT Samples[MIXPILOT_MIX_RING_CAPACITY_FRAMES * 2];
} MIXPILOT_MIX_RING, *PMIXPILOT_MIX_RING;

extern MIXPILOT_MIX_RING g_MixPilotMixRing;

// Exactly one ACX capture stream owns the consumer side of this SPSC ring.
__forceinline BOOLEAN MixPilotMixRingTryActivate()
{
    if (InterlockedCompareExchange(&g_MixPilotMixRing.Active, -1, 0) != 0)
        return FALSE;

    // Block new producers/consumers and let any operation that observed the
    // old active state finish before resetting the ring read cursor.
    while (InterlockedCompareExchange(&g_MixPilotMixRing.Writers, 0, 0) != 0 ||
           InterlockedCompareExchange(&g_MixPilotMixRing.Readers, 0, 0) != 0)
    {
        YieldProcessor();
    }

    const LONG64 write = InterlockedCompareExchange64(&g_MixPilotMixRing.WriteFrame, 0, 0);
    InterlockedExchange64(&g_MixPilotMixRing.ReadFrame, write);
    InterlockedExchange(&g_MixPilotMixRing.Active, 1);
    return TRUE;
}

__forceinline VOID MixPilotMixRingSetActive(_In_ BOOLEAN Active)
{
    if (Active)
    {
        (void)MixPilotMixRingTryActivate();
    }
    else
    {
        // Close the gate first. Operations that already observed Active=1
        // finish before Pause returns; new operations see inactive and exit.
        InterlockedExchange(&g_MixPilotMixRing.Active, 0);
        while (InterlockedCompareExchange(&g_MixPilotMixRing.Writers, 0, 0) != 0 ||
               InterlockedCompareExchange(&g_MixPilotMixRing.Readers, 0, 0) != 0)
        {
            YieldProcessor();
        }
    }
}

// Called by the sequential WDF IOCTL queue: one producer, no allocations.
__forceinline ULONG MixPilotMixRingWrite(
    _In_reads_(FrameCount * 2) const SHORT* Samples,
    _In_ ULONG FrameCount)
{
    if (Samples == nullptr || FrameCount == 0)
        return 0;

    // Enter before checking Active. Pause closes the gate and then waits for
    // writers that already observed the active state to publish/finish.
    InterlockedIncrement(&g_MixPilotMixRing.Writers);
    if (InterlockedCompareExchange(&g_MixPilotMixRing.Active, 0, 0) != 1)
    {
        InterlockedDecrement(&g_MixPilotMixRing.Writers);
        return 0;
    }

    // Snapshot the SPSC cursors once per packet. If the consumer advances
    // during the copy, the producer merely leaves a little extra free space;
    // it never overwrites unread frames.
    const LONG64 write = InterlockedCompareExchange64(&g_MixPilotMixRing.WriteFrame, 0, 0);
    const LONG64 read = InterlockedCompareExchange64(&g_MixPilotMixRing.ReadFrame, 0, 0);
    const LONG64 queued = write > read ? write - read : 0;
    const ULONG freeFrames = queued >= MIXPILOT_MIX_RING_CAPACITY_FRAMES
        ? 0
        : MIXPILOT_MIX_RING_CAPACITY_FRAMES - static_cast<ULONG>(queued);
    const ULONG accepted = FrameCount < freeFrames ? FrameCount : freeFrames;

    for (ULONG frame = 0; frame < accepted; ++frame)
    {
        const ULONG index = static_cast<ULONG>(
            (write + frame) % MIXPILOT_MIX_RING_CAPACITY_FRAMES) * 2;
        g_MixPilotMixRing.Samples[index] = Samples[frame * 2];
        g_MixPilotMixRing.Samples[index + 1] = Samples[frame * 2 + 1];
    }

    // Publish the completed packet only after all of its samples are written.
    InterlockedExchange64(&g_MixPilotMixRing.WriteFrame, write + accepted);
    if (accepted < FrameCount)
    {
        InterlockedExchangeAdd64(
            &g_MixPilotMixRing.DroppedFrames, static_cast<LONG64>(FrameCount - accepted));
    }

    InterlockedDecrement(&g_MixPilotMixRing.Writers);
    return accepted;
}

// Called by the ACX capture packet callback at DISPATCH_LEVEL.
__forceinline ULONG MixPilotMixRingRead(
    _Out_writes_bytes_(FrameCount * 4) SHORT* Destination,
    _In_ ULONG FrameCount)
{
    if (Destination == nullptr || FrameCount == 0)
        return 0;

    ULONG copied = 0;
    InterlockedIncrement(&g_MixPilotMixRing.Readers);
    if (InterlockedCompareExchange(&g_MixPilotMixRing.Active, 0, 0) == 1)
    {
        const LONG64 read = InterlockedCompareExchange64(&g_MixPilotMixRing.ReadFrame, 0, 0);
        const LONG64 write = InterlockedCompareExchange64(&g_MixPilotMixRing.WriteFrame, 0, 0);
        const LONG64 available = write > read ? write - read : 0;
        copied = static_cast<ULONG>((available < FrameCount) ? available : FrameCount);

        for (ULONG frame = 0; frame < copied; ++frame)
        {
            const ULONG index = static_cast<ULONG>(
                (read + frame) % MIXPILOT_MIX_RING_CAPACITY_FRAMES) * 2;
            Destination[frame * 2] = g_MixPilotMixRing.Samples[index];
            Destination[frame * 2 + 1] = g_MixPilotMixRing.Samples[index + 1];
        }
        InterlockedExchange64(&g_MixPilotMixRing.ReadFrame, read + copied);
    }

    if (copied < FrameCount)
    {
        RtlZeroMemory(Destination + copied * 2, (FrameCount - copied) * sizeof(SHORT));
    }

    InterlockedDecrement(&g_MixPilotMixRing.Readers);
    return copied;
}
