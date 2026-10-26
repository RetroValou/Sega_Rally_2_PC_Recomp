/* dinput.c — DirectInput 5 for the native host (M3 spike): the interfaces
 * MGInput uses (DirectInputCreateA, IDirectInputA, IDirectInputDevice(2)A
 * for the keyboard and the mouse), every method logged once, devices that
 * report nothing pressed. This is where a scenario's keys will be fed in,
 * as the test hook's proxy dinput.dll does under Wine. COM objects in guest
 * memory with shim vtables (win32hle's hle_com_*). */
#include <stdio.h>
#include <string.h>
#include "win32hle.h"

#define DI_OK 0u
#define DIERR_INVALIDPARAM 0x80070057u

static void seen(const char *what)
{
    static const char *logged[64];
    for (int i = 0; i < 64; i++) {
        if (logged[i] == what)
            return;
        if (!logged[i]) {
            logged[i] = what;
            fprintf(stderr, "[dinput] %s\n", what);
            return;
        }
    }
}

/* ---- IDirectInputDevice2A ---- */
static const uint8_t GUID_SysMouse[16] = { 0x60, 0x2b, 0x1d, 0x6f, 0xa0, 0xd5, 0xcf, 0x11,
                                           0xbf, 0xc7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00 };
static const uint8_t GUID_SysKeyboard[16] = { 0x61, 0x2b, 0x1d, 0x6f, 0xa0, 0xd5, 0xcf, 0x11,
                                              0xbf, 0xc7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00 };
static const struct { const uint8_t *guid; uint32_t type; const char *name; } dev[] = {
    { GUID_SysMouse, 0x0202, "Mouse" },                 /* DIDEVTYPE_MOUSE, TRADITIONAL */
    { GUID_SysKeyboard, 0x0403, "Keyboard" },           /* DIDEVTYPE_KEYBOARD, PCENH */
};
static uint32_t device_vtbl;

static void fill_instance(uint32_t di, int i)
{
    uint8_t *p = (uint8_t *)hle_ptr(di);
    memset(p, 0, 0x244);
    MEM32(di) = 0x244;
    memcpy(p + 4, dev[i].guid, 16);
    memcpy(p + 20, dev[i].guid, 16);
    MEM32(di + 36) = dev[i].type;
    strcpy((char *)p + 40, dev[i].name);
    strcpy((char *)p + 300, dev[i].name);
}


static void d_QueryInterface(void)                       /* any IDirectInputDevice*A: this object */
{
    fprintf(stderr, "[dinput] Device::QueryInterface {%08x} -> this\n", A32(1) ? (unsigned)MEM32(A32(1)) : 0u);
    if (A32(2))
        MEM32(A32(2)) = A32(0);
    MEM32(A32(0) + 4)++;
    RET(DI_OK, 3);
}
static void d_AddRef(void) { RET(++MEM32(A32(0) + 4), 1); }
static void d_Release(void) { RET(--MEM32(A32(0) + 4), 1); }
/* (this, &DIDEVCAPS): size, flags (DIDC_ATTACHED), devType, axes, buttons,
 * POVs; MGInput reads the type byte to tell the keyboard (3) from the rest */
static void d_GetCapabilities(void)
{
    static const uint32_t axes[] = { 3, 0 }, buttons[] = { 3, 256 };
    int i = (int)MEM32(A32(0) + 8);
    seen("Device::GetCapabilities");
    if (!A32(1))
        RET(DIERR_INVALIDPARAM, 2);
    MEM32(A32(1) + 4) = 1;
    MEM32(A32(1) + 8) = dev[i].type;
    MEM32(A32(1) + 12) = axes[i];
    MEM32(A32(1) + 16) = buttons[i];
    MEM32(A32(1) + 20) = 0;
    RET(DI_OK, 2);
}
static void d_EnumObjects(void) { seen("Device::EnumObjects"); RET(DI_OK, 4); }
static void d_GetProperty(void) { seen("Device::GetProperty"); RET(DI_OK, 3); }
static void d_SetProperty(void) { seen("Device::SetProperty"); RET(DI_OK, 3); }
static void d_Acquire(void) { seen("Device::Acquire"); RET(DI_OK, 1); }
static void d_Unacquire(void) { seen("Device::Unacquire"); RET(DI_OK, 1); }
const uint8_t *sr2_harness_keys(void);                  /* harness.c: the scenario's keys, or NULL */

static void d_GetDeviceState(void)                       /* (this, size, data): the scenario's keys, else nothing */
{
    const uint8_t *keys = sr2_harness_keys();
    seen("Device::GetDeviceState");
    if (A32(2) && A32(1) < 0x10000u)
        memset(APTR(2), 0, A32(1));
    if (keys && MEM32(A32(0) + 8) == 1 && A32(2) && A32(1) >= 256)   /* the keyboard */
        memcpy(APTR(2), keys, 256);
    RET(DI_OK, 3);
}
static void d_GetDeviceData(void)                        /* (this, size, data, &count, flags): no event */
{
    seen("Device::GetDeviceData");
    if (A32(3))
        MEM32(A32(3)) = 0;
    RET(DI_OK, 5);
}
static void d_SetDataFormat(void) { seen("Device::SetDataFormat"); RET(DI_OK, 2); }
static void d_SetEventNotification(void) { seen("Device::SetEventNotification"); RET(DI_OK, 2); }
static void d_SetCooperativeLevel(void) { seen("Device::SetCooperativeLevel"); RET(DI_OK, 3); }
static void d_GetObjectInfo(void) { seen("Device::GetObjectInfo"); RET(DIERR_INVALIDPARAM, 4); }
static void d_GetDeviceInfo(void)                        /* (this, &instance): the device it was created for (+8) */
{
    seen("Device::GetDeviceInfo");
    if (!A32(1))
        RET(DIERR_INVALIDPARAM, 2);
    fill_instance(A32(1), (int)MEM32(A32(0) + 8));
    RET(DI_OK, 2);
}
static void d_RunControlPanel(void) { seen("Device::RunControlPanel"); RET(DI_OK, 3); }
static void d_Initialize(void) { seen("Device::Initialize"); RET(DI_OK, 4); }
/* IDirectInputDevice2A */
static void d_CreateEffect(void) { seen("Device::CreateEffect"); RET(DIERR_INVALIDPARAM, 5); }
static void d_EnumEffects(void) { seen("Device::EnumEffects"); RET(DI_OK, 4); }
static void d_GetEffectInfo(void) { seen("Device::GetEffectInfo"); RET(DIERR_INVALIDPARAM, 3); }
static void d_GetForceFeedbackState(void) { seen("Device::GetForceFeedbackState"); RET(DIERR_INVALIDPARAM, 2); }
static void d_SendForceFeedbackCommand(void) { seen("Device::SendForceFeedbackCommand"); RET(DIERR_INVALIDPARAM, 2); }
static void d_EnumCreatedEffectObjects(void) { seen("Device::EnumCreatedEffectObjects"); RET(DI_OK, 4); }
static void d_Escape(void) { seen("Device::Escape"); RET(DIERR_INVALIDPARAM, 2); }
static void d_Poll(void) { seen("Device::Poll"); RET(DI_OK, 1); }
static void d_SendDeviceData(void) { seen("Device::SendDeviceData"); RET(DI_OK, 5); }

static const win32hle_shim device_methods[] = {
    { "IDirectInputDevice2A::QueryInterface", d_QueryInterface },
    { "IDirectInputDevice2A::AddRef", d_AddRef },
    { "IDirectInputDevice2A::Release", d_Release },
    { "IDirectInputDevice2A::GetCapabilities", d_GetCapabilities },
    { "IDirectInputDevice2A::EnumObjects", d_EnumObjects },
    { "IDirectInputDevice2A::GetProperty", d_GetProperty },
    { "IDirectInputDevice2A::SetProperty", d_SetProperty },
    { "IDirectInputDevice2A::Acquire", d_Acquire },
    { "IDirectInputDevice2A::Unacquire", d_Unacquire },
    { "IDirectInputDevice2A::GetDeviceState", d_GetDeviceState },
    { "IDirectInputDevice2A::GetDeviceData", d_GetDeviceData },
    { "IDirectInputDevice2A::SetDataFormat", d_SetDataFormat },
    { "IDirectInputDevice2A::SetEventNotification", d_SetEventNotification },
    { "IDirectInputDevice2A::SetCooperativeLevel", d_SetCooperativeLevel },
    { "IDirectInputDevice2A::GetObjectInfo", d_GetObjectInfo },
    { "IDirectInputDevice2A::GetDeviceInfo", d_GetDeviceInfo },
    { "IDirectInputDevice2A::RunControlPanel", d_RunControlPanel },
    { "IDirectInputDevice2A::Initialize", d_Initialize },
    { "IDirectInputDevice2A::CreateEffect", d_CreateEffect },
    { "IDirectInputDevice2A::EnumEffects", d_EnumEffects },
    { "IDirectInputDevice2A::GetEffectInfo", d_GetEffectInfo },
    { "IDirectInputDevice2A::GetForceFeedbackState", d_GetForceFeedbackState },
    { "IDirectInputDevice2A::SendForceFeedbackCommand", d_SendForceFeedbackCommand },
    { "IDirectInputDevice2A::EnumCreatedEffectObjects", d_EnumCreatedEffectObjects },
    { "IDirectInputDevice2A::Escape", d_Escape },
    { "IDirectInputDevice2A::Poll", d_Poll },
    { "IDirectInputDevice2A::SendDeviceData", d_SendDeviceData },
    { NULL, NULL },
};

/* ---- IDirectInputA ---- */
static void i_QueryInterface(void)                       /* any IDirectInput*A: this object (IDirectInput2A's one method more is last) */
{
    fprintf(stderr, "[dinput] IDirectInputA::QueryInterface {%08x}\n", A32(1) ? (unsigned)MEM32(A32(1)) : 0u);
    if (A32(2))
        MEM32(A32(2)) = A32(0);
    MEM32(A32(0) + 4)++;
    RET(DI_OK, 3);
}
static void i_AddRef(void) { RET(++MEM32(A32(0) + 4), 1); }
static void i_Release(void) { RET(--MEM32(A32(0) + 4), 1); }
static void i_CreateDevice(void)                         /* (this, guid, &device, outer) */
{
    const uint8_t *g = (const uint8_t *)APTR(1);
    fprintf(stderr, "[dinput] CreateDevice {%08x}\n", g ? (unsigned)MEM32(A32(1)) : 0u);
    if (!device_vtbl)
        device_vtbl = hle_com_vtable(device_methods);
    int which = g && !memcmp(g, GUID_SysKeyboard, 16);
    if (A32(2)) {
        uint32_t obj = hle_com_new(device_vtbl, 16);
        MEM32(obj + 8) = (uint32_t)which;
        MEM32(A32(2)) = obj;
    }
    RET(DI_OK, 4);
}
/* (this, type, callback, ref, flags): the keyboard and the mouse, no joystick.
 * DIDEVICEINSTANCEA: size, guidInstance, guidProduct, devType, two names of
 * 260, guidFFDriver, usage page and usage: 0x244 bytes. */
static void i_EnumDevices(void)
{
    uint32_t type = A32(1), cb = A32(2), ref = A32(3);
    fprintf(stderr, "[dinput] EnumDevices(type %u)\n", type);
    for (int i = 0; i < 2; i++) {
        if (type && type != (dev[i].type & 0xff))
            continue;
        uint32_t mark = hle_scratch_mark(), di = hle_scratch(0x244);
        fill_instance(di, i);
        uint32_t args[2] = { di, ref };
        uint32_t go = hle_call_guest(cb, 2, args);
        hle_scratch_release(mark);
        if (!go)                                        /* DIENUM_STOP */
            break;
    }
    RET(DI_OK, 5);
}
static void i_GetDeviceStatus(void) { seen("IDirectInputA::GetDeviceStatus"); RET(DI_OK, 2); }
static void i_RunControlPanel(void) { seen("IDirectInputA::RunControlPanel"); RET(DI_OK, 3); }
static void i_Initialize(void) { seen("IDirectInputA::Initialize"); RET(DI_OK, 3); }
static void i_FindDevice(void) { seen("IDirectInput2A::FindDevice"); RET(DIERR_INVALIDPARAM, 4); }

static const win32hle_shim dinput_methods[] = {
    { "IDirectInputA::QueryInterface", i_QueryInterface },
    { "IDirectInputA::AddRef", i_AddRef },
    { "IDirectInputA::Release", i_Release },
    { "IDirectInputA::CreateDevice", i_CreateDevice },
    { "IDirectInputA::EnumDevices", i_EnumDevices },
    { "IDirectInputA::GetDeviceStatus", i_GetDeviceStatus },
    { "IDirectInputA::RunControlPanel", i_RunControlPanel },
    { "IDirectInputA::Initialize", i_Initialize },
    { "IDirectInput2A::FindDevice", i_FindDevice },
    { NULL, NULL },
};

static void DirectInputCreateA(void)                     /* (hinst, version, &di, outer) */
{
    static uint32_t vt;
    fprintf(stderr, "[dinput] DirectInputCreateA ver %x\n", A32(1));
    if (!vt)
        vt = hle_com_vtable(dinput_methods);
    if (A32(2))
        MEM32(A32(2)) = hle_com_new(vt, 8);
    RET(DI_OK, 4);
}

static const win32hle_shim dinput_exports[] = {
    { "DirectInputCreateA", DirectInputCreateA },
    { NULL, NULL },
};

void sr2_dinput_register(void)
{
    win32hle_register(dinput_exports);
}
