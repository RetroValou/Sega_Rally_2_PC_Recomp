/* dinput.c — DirectInput 5 as the game uses it (MGInput: DirectInputCreateA
 * version 0x500, IDirectInput2A, IDirectInputDevice2A; docs/game/musashi.md
 * § Input): the keyboard and the mouse, and one joystick per game pad the
 * platform has (the game takes the keyboard and pads, owner 2026-10-26).
 * Keys and pads come from src/hal: in a test run the platform gives the
 * scenario's keys and no pad, as the oracle has none. COM objects in guest
 * memory with shim vtables (win32hle's hle_com_*).
 *
 * Device object: +0 vtable, +4 references, +8 device index (0 mouse,
 * 1 keyboard, 2 + k pad k), +12 / +16 the axis range DIPROP_RANGE set
 * (default 0..65535, DirectInput's). */
#include <stdio.h>
#include <string.h>
#include "win32hle.h"
#include "hal.h"

#define DI_OK 0u
#define DIERR_INVALIDPARAM 0x80070057u
#define DEV_SIZE 24u
#define JOY_FIRST 2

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

static const uint8_t GUID_SysMouse[16] = { 0x60, 0x2b, 0x1d, 0x6f, 0xa0, 0xd5, 0xcf, 0x11,
                                           0xbf, 0xc7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00 };
static const uint8_t GUID_SysKeyboard[16] = { 0x61, 0x2b, 0x1d, 0x6f, 0xa0, 0xd5, 0xcf, 0x11,
                                              0xbf, 0xc7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00 };
/* a pad's instance GUID: the keyboard's with 0x70 + k as its first byte */
static void pad_guid(uint8_t *g, int k)
{
    memcpy(g, GUID_SysKeyboard, 16);
    g[0] = (uint8_t)(0x70 + k);
}

static int ndevices(void)
{
    return JOY_FIRST + hal_pad_count();
}

static uint32_t dev_type(int i)
{
    return i == 0 ? 0x0202u                     /* DIDEVTYPE_MOUSE, TRADITIONAL */
         : i == 1 ? 0x0403u                     /* DIDEVTYPE_KEYBOARD, PCENH */
         : 0x0504u;                             /* DIDEVTYPE_JOYSTICK, GAMEPAD */
}

/* DIDEVICEINSTANCEA: size, guidInstance, guidProduct, devType, two names of
 * 260, guidFFDriver, usage page and usage: 0x244 bytes */
static void fill_instance(uint32_t di, int i)
{
    uint8_t *p = (uint8_t *)hle_ptr(di);
    const char *name = i == 0 ? "Mouse" : i == 1 ? "Keyboard" : hal_pad_name(i - JOY_FIRST);
    memset(p, 0, 0x244);
    MEM32(di) = 0x244;
    if (i < JOY_FIRST)
        memcpy(p + 4, i ? GUID_SysKeyboard : GUID_SysMouse, 16);
    else
        pad_guid(p + 4, i - JOY_FIRST);
    memcpy(p + 20, p + 4, 16);
    MEM32(di + 36) = dev_type(i);
    snprintf((char *)p + 40, 260, "%s", name ? name : "Gamepad");
    snprintf((char *)p + 300, 260, "%s", name ? name : "Gamepad");
}

/* ---- IDirectInputDevice2A ---- */
static uint32_t device_vtbl;

static void d_QueryInterface(void)                       /* any IDirectInputDevice*A: this object */
{
    seen("Device::QueryInterface");
    if (A32(2))
        MEM32(A32(2)) = A32(0);
    MEM32(A32(0) + 4)++;
    RET(DI_OK, 3);
}
static void d_AddRef(void) { RET(++MEM32(A32(0) + 4), 1); }
static void d_Release(void) { RET(MEM32(A32(0) + 4) ? --MEM32(A32(0) + 4) : 0, 1); }
/* (this, &DIDEVCAPS): size, flags (DIDC_ATTACHED), devType, axes, buttons,
 * POVs; MGInput reads the type byte to tell the keyboard (3) from the rest */
static void d_GetCapabilities(void)
{
    int i = (int)MEM32(A32(0) + 8);
    seen("Device::GetCapabilities");
    if (!A32(1))
        RET(DIERR_INVALIDPARAM, 2);
    MEM32(A32(1) + 4) = 1;
    MEM32(A32(1) + 8) = dev_type(i);
    MEM32(A32(1) + 12) = i == 0 ? 3 : i == 1 ? 0 : HAL_PAD_AXES;
    MEM32(A32(1) + 16) = i == 0 ? 3 : i == 1 ? 256 : HAL_PAD_BUTTONS;
    MEM32(A32(1) + 20) = i >= JOY_FIRST;
    RET(DI_OK, 2);
}

/* a pad's objects, for EnumObjects: guidType's first dword (the rest is
 * {..-C9F3-11CF-BFC7-444553540000}), offset in DIJOYSTATE, type */
static const struct { uint32_t guid0, ofs, type; const char *name; } JOY_OBJ[] = {
    { 0xA36D02E0, 0, 2 | 0 << 8, "X Axis" }, { 0xA36D02E1, 4, 2 | 1 << 8, "Y Axis" },
    { 0xA36D02E2, 8, 2 | 2 << 8, "Z Axis" }, { 0xA36D02F4, 12, 2 | 3 << 8, "X Rotation" },
    { 0xA36D02F5, 16, 2 | 4 << 8, "Y Rotation" }, { 0xA36D02E3, 20, 2 | 5 << 8, "Z Rotation" },
    { 0xA36D02F2, 32, 0x10 | 0 << 8, "Hat" },
};
static void d_EnumObjects(void)                          /* (this, cb(DIDEVICEOBJECTINSTANCEA*, ref), ref, flags) */
{
    int i = (int)MEM32(A32(0) + 8);
    uint32_t cb = A32(1), ref = A32(2), flags = A32(3) & 0xff;
    seen("Device::EnumObjects");
    if (i < JOY_FIRST)
        RET(DI_OK, 4);
    int n = (int)(sizeof JOY_OBJ / sizeof *JOY_OBJ) + HAL_PAD_BUTTONS;
    for (int k = 0; k < n; k++) {
        uint32_t g0, ofs, type;
        char name[32];
        if (k < (int)(sizeof JOY_OBJ / sizeof *JOY_OBJ)) {
            g0 = JOY_OBJ[k].guid0, ofs = JOY_OBJ[k].ofs, type = JOY_OBJ[k].type;
            snprintf(name, sizeof name, "%s", JOY_OBJ[k].name);
        } else {
            int b = k - (int)(sizeof JOY_OBJ / sizeof *JOY_OBJ);
            g0 = 0xA36D02F0, ofs = 48u + (uint32_t)b, type = 4u | (uint32_t)b << 8;   /* GUID_Button, PSHBUTTON */
            snprintf(name, sizeof name, "Button %d", b);
        }
        if (flags && !(type & flags))
            continue;
        uint32_t mark = hle_scratch_mark(), o = hle_scratch(0x13c);   /* DIDEVICEOBJECTINSTANCEA, DirectX 5 */
        uint8_t *p = (uint8_t *)hle_ptr(o);
        MEM32(o) = 0x13c;
        MEM32(o + 4) = g0;
        memcpy(p + 8, GUID_SysKeyboard + 4, 12);        /* the shared tail of the axis GUIDs */
        p[8] = 0xf3, p[9] = 0xc9;
        MEM32(o + 20) = ofs;
        MEM32(o + 24) = type;
        snprintf((char *)p + 32, 260, "%s", name);
        uint32_t a[2] = { o, ref };
        uint32_t go = hle_call_guest(cb, 2, a);
        hle_scratch_release(mark);
        if (!go)
            break;
    }
    RET(DI_OK, 4);
}
static void d_GetProperty(void) { seen("Device::GetProperty"); RET(DI_OK, 3); }
static void d_SetProperty(void)                          /* (this, property, DIPROPHEADER*) */
{
    seen("Device::SetProperty");
    if (A32(2) && MEM32(A32(0) + 8) >= JOY_FIRST) {
        static int n;
        if (n++ < 24)
            fprintf(stderr, "[dinput] SetProperty %u obj %u how %u: %d %d\n", A32(1), MEM32(A32(2) + 8), MEM32(A32(2) + 12),
                    (int32_t)MEM32(A32(2) + 16), (int32_t)MEM32(A32(2) + 20));
    }
    if (A32(1) == 4 && A32(2)) {                         /* DIPROP_RANGE: lMin, lMax after the 16-byte header */
        MEM32(A32(0) + 12) = MEM32(A32(2) + 16);
        MEM32(A32(0) + 16) = MEM32(A32(2) + 20);
    }
    RET(DI_OK, 3);
}
static void d_Acquire(void) { seen("Device::Acquire"); RET(DI_OK, 1); }
static void d_Unacquire(void) { seen("Device::Unacquire"); RET(DI_OK, 1); }

static void d_GetDeviceState(void)                       /* (this, size, data) */
{
    uint32_t dev = A32(0), size = A32(1), data = A32(2);
    int i = (int)MEM32(dev + 8);
    seen("Device::GetDeviceState");
    if (!data || size >= 0x10000u)
        RET(DIERR_INVALIDPARAM, 3);
    hal_pump();
    memset(hle_ptr(data), 0, size);
    if (i == 1 && size >= 256)                           /* the keyboard */
        memcpy(hle_ptr(data), hal_keyboard(), 256);
    if (i >= JOY_FIRST && size >= 80) {                  /* DIJOYSTATE (or the start of DIJOYSTATE2) */
        hal_pad p;
        int32_t lo = (int32_t)MEM32(dev + 12), hi = (int32_t)MEM32(dev + 16);
        if (hal_pad_state(i - JOY_FIRST, &p)) {
            for (int a = 0; a < HAL_PAD_AXES; a++)
                MEM32(data + 4u * (uint32_t)a) = (uint32_t)(lo + (int32_t)(((int64_t)p.axis[a] + 32768) * (hi - lo) / 65535));
            MEM32(data + 32) = p.hat < 0 ? 0xffffffffu : (uint32_t)p.hat;
            MEM32(data + 36) = MEM32(data + 40) = MEM32(data + 44) = 0xffffffffu;
            for (int b = 0; b < HAL_PAD_BUTTONS; b++)
                MEM8(data + 48u + (uint32_t)b) = p.button[b] ? 0x80 : 0;
        }
    }
    RET(DI_OK, 3);
}
static void d_GetDeviceData(void)                        /* (this, size, data, &count, flags): no event */
{
    seen("Device::GetDeviceData");
    if (A32(3))
        MEM32(A32(3)) = 0;
    RET(DI_OK, 5);
}
/* (this, DIDATAFORMAT*): size, object size, flags, data size, object count,
 * objects (guid*, offset, type, flags: 16 bytes each); logged once per
 * device, the joystick's layout is the game's to choose */
static void d_SetDataFormat(void)
{
    uint32_t f = A32(1);
    int i = (int)MEM32(A32(0) + 8);
    static int told[8];
    if (f && i < 8 && !told[i]) {
        told[i] = 1;
        uint32_t n = MEM32(f + 16), objs = MEM32(f + 20);
        fprintf(stderr, "[dinput] device %d SetDataFormat: flags %x, %u bytes, %u objects\n", i, MEM32(f + 8), MEM32(f + 12), n);
        for (uint32_t k = 0; i >= JOY_FIRST && k < n && k < 64; k++) {
            uint32_t o = objs + 16 * k, g = MEM32(o);
            fprintf(stderr, "[dinput]   obj %u: guid %08x ofs %u type %08x flags %x\n", k, g ? MEM32(g) : 0, MEM32(o + 4), MEM32(o + 8), MEM32(o + 12));
        }
    }
    RET(DI_OK, 2);
}
static void d_SetEventNotification(void) { seen("Device::SetEventNotification"); RET(DI_OK, 2); }
static void d_SetCooperativeLevel(void) { seen("Device::SetCooperativeLevel"); RET(DI_OK, 3); }
static void d_GetObjectInfo(void) { seen("Device::GetObjectInfo"); RET(DIERR_INVALIDPARAM, 4); }
static void d_GetDeviceInfo(void)                        /* (this, &instance): the device it was created for */
{
    seen("Device::GetDeviceInfo");
    if (!A32(1))
        RET(DIERR_INVALIDPARAM, 2);
    fill_instance(A32(1), (int)MEM32(A32(0) + 8));
    RET(DI_OK, 2);
}
static void d_RunControlPanel(void) { seen("Device::RunControlPanel"); RET(DI_OK, 3); }
static void d_Initialize(void) { seen("Device::Initialize"); RET(DI_OK, 4); }
/* IDirectInputDevice2A: no force feedback */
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

/* ---- IDirectInputA / IDirectInput2A ---- */
static void i_QueryInterface(void)                       /* any IDirectInput*A: this object (IDirectInput2A's one method more is last) */
{
    seen("IDirectInputA::QueryInterface");
    if (A32(2))
        MEM32(A32(2)) = A32(0);
    MEM32(A32(0) + 4)++;
    RET(DI_OK, 3);
}
static void i_AddRef(void) { RET(++MEM32(A32(0) + 4), 1); }
static void i_Release(void) { RET(MEM32(A32(0) + 4) ? --MEM32(A32(0) + 4) : 0, 1); }
static void i_CreateDevice(void)                         /* (this, guid, &device, outer) */
{
    const uint8_t *g = (const uint8_t *)APTR(1);
    int which = -1;
    uint8_t pg[16];
    if (!device_vtbl)
        device_vtbl = hle_com_vtable(device_methods);
    if (g && !memcmp(g, GUID_SysMouse, 16))
        which = 0;
    else if (g && !memcmp(g, GUID_SysKeyboard, 16))
        which = 1;
    for (int k = 0; g && which < 0 && k < hal_pad_count(); k++) {
        pad_guid(pg, k);
        if (!memcmp(g, pg, 16))
            which = JOY_FIRST + k;
    }
    fprintf(stderr, "[dinput] CreateDevice {%08x} -> device %d\n", g ? (unsigned)MEM32(A32(1)) : 0u, which);
    if (which < 0)
        RET(DIERR_INVALIDPARAM, 4);
    if (A32(2)) {
        uint32_t obj = hle_com_new(device_vtbl, DEV_SIZE);
        MEM32(obj + 8) = (uint32_t)which;
        MEM32(obj + 12) = 0;
        MEM32(obj + 16) = 65535;
        MEM32(A32(2)) = obj;
    }
    RET(DI_OK, 4);
}
static void i_EnumDevices(void)                          /* (this, type, callback, ref, flags) */
{
    uint32_t type = A32(1), cb = A32(2), ref = A32(3);
    fprintf(stderr, "[dinput] EnumDevices(type %u): %d pad(s)\n", type, hal_pad_count());
    for (int i = 0; i < ndevices(); i++) {
        if (type && type != (dev_type(i) & 0xff))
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

void dinput_register(void)
{
    win32hle_register(dinput_exports);
}
