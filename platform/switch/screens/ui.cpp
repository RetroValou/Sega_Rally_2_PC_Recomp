/* ui.cpp — the Nintendo Switch's own screens (the Switch's copy of platform/vita/screens/ui.cpp,
 * owner 2026-12-06 « fais comme sur vita »), drawn with Dear ImGui (extern/imgui, MIT, fetched by
 * scripts/setup_vita.py; THIRD_PARTY.md) through Mesa on the window: the progress of the drawing
 * programs made at each start (gfx_gl.c's gfxgl_compile_all: Mesa keeps no shader cache here), and
 * the release's start screen: the graphics choice (graphics.c). Our own small renderer: one program
 * (positions, texture coordinates, colours), the font atlas as a texture, each command's triangles
 * in its clip rectangle. Laid out in the Vita's 960-wide space (960x540, the screen's 16:9), drawn at
 * the window's size: the font made at that size (sharp at 1080p). Called before the game's render
 * thread starts, on the thread that holds the context (hal_switch.c hal_init). */
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <glad/glad.h>
#include <switch.h>
#include "imgui.h"
#include "graphics.h"
extern "C" uint64_t sr2_nx_pad_read(int i, int update, HidAnalogStickState *l, HidAnalogStickState *r);   /* hal_switch.c */

extern "C" const char *gl_host_shader_head(void);  /* hal_switch.c */
extern "C" void gl_host_size(int *w, int *h);
extern "C" void gl_host_swap(void);

namespace {
const float W = 960.0f, H = 540.0f;             /* the layout's space */
float S = 1.0f;                                 /* the window's pixels per unit of it */
int FW = 960, FH = 540;                         /* the window */
GLuint prog, atlas;
GLint u_scale, u_tex;
bool ready, failed;

const char *VS =
    "attribute vec2 a_pos; attribute vec2 a_uv; attribute vec4 a_col;\n"
    "uniform vec4 u_scale; varying vec2 v_uv; varying vec4 v_col;\n"
    "void main() {\n"
    "    gl_Position = vec4(a_pos.x * u_scale.x - 1.0, 1.0 - a_pos.y * u_scale.y, 0.0, 1.0);\n"
    "    v_uv = a_uv; v_col = a_col;\n"
    "}\n";
const char *FS =
    "uniform sampler2D u_tex; varying vec2 v_uv; varying vec4 v_col;\n"
    "void main() { gl_FragColor = v_col * texture2D(u_tex, v_uv); }\n";

GLuint shader(GLenum kind, const char *body)
{
    const char *src[2] = { gl_host_shader_head(), body };
    GLuint s = glCreateShader(kind);
    glShaderSource(s, 2, src, nullptr);
    glCompileShader(s);
    return s;
}

bool init()
{
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.BackendRendererName = "sr2_mesa";
    io.DisplaySize = ImVec2(W, H);
    gl_host_size(&FW, &FH);
    S = float(FH) / H;
    ImFontConfig font;
    font.SizePixels = 26 * S;                   /* rasterised at the window's size, shown at 26 units */
    io.Fonts->AddFontDefault(&font);
    io.FontGlobalScale = 1.0f / S;
    unsigned char *pixels;
    int w, h;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
    glGenTextures(1, &atlas);
    glBindTexture(GL_TEXTURE_2D, atlas);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    io.Fonts->SetTexID(ImTextureID(uintptr_t(atlas)));
    ImGui::StyleColorsDark();
    ImGuiStyle &style = ImGui::GetStyle();
    style.WindowRounding = 6, style.FrameRounding = 4, style.WindowPadding = ImVec2(24, 20);
    style.ItemSpacing = ImVec2(10, 14);
    prog = glCreateProgram();
    glAttachShader(prog, shader(GL_VERTEX_SHADER, VS));
    glAttachShader(prog, shader(GL_FRAGMENT_SHADER, FS));
    glBindAttribLocation(prog, 0, "a_pos");
    glBindAttribLocation(prog, 1, "a_uv");
    glBindAttribLocation(prog, 2, "a_col");
    glLinkProgram(prog);
    GLint ok = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        fprintf(stderr, "[ui] its program did not build: no screen drawn\n");
        return false;
    }
    u_scale = glGetUniformLocation(prog, "u_scale");
    u_tex = glGetUniformLocation(prog, "u_tex");
    return true;
}

void draw(const ImDrawData *data)
{
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, FW, FH);
    glDisable(GL_SCISSOR_TEST);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_SCISSOR_TEST);
    glUseProgram(prog);
    glUniform4f(u_scale, 2.0f / W, 2.0f / H, 0, 0);
    glUniform1i(u_tex, 0);
    for (int a = 0; a < 3; a++)
        glEnableVertexAttribArray(GLuint(a));
    for (const ImDrawList *list : data->CmdLists) {
        const ImDrawVert *vtx = list->VtxBuffer.Data;
        const ImDrawIdx *idx = list->IdxBuffer.Data;
        for (const ImDrawCmd &cmd : list->CmdBuffer) {
            if (cmd.UserCallback || !cmd.ElemCount)
                continue;
            const int x0 = int(cmd.ClipRect.x * S), y0 = int(cmd.ClipRect.y * S), x1 = int(cmd.ClipRect.z * S),
                      y1 = int(cmd.ClipRect.w * S);
            if (x1 <= x0 || y1 <= y0)
                continue;
            glScissor(x0, FH - y1, x1 - x0, y1 - y0);
            glBindTexture(GL_TEXTURE_2D, GLuint(uintptr_t(cmd.GetTexID())));
            const ImDrawVert *v = vtx + cmd.VtxOffset;
            glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(ImDrawVert), &v->pos);
            glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(ImDrawVert), &v->uv);
            glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(ImDrawVert), &v->col);
            glDrawElements(GL_TRIANGLES, GLsizei(cmd.ElemCount), sizeof(ImDrawIdx) == 2 ? GL_UNSIGNED_SHORT : GL_UNSIGNED_INT,
                           idx + cmd.IdxOffset);
        }
    }
    for (int a = 0; a < 3; a++)
        glDisableVertexAttribArray(GLuint(a));
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    gl_host_swap();
}
} // namespace

/* « Loading shaders... », a bar and done / total, shown at once */
extern "C" void sr2_ui_progress(int done, int total)
{
    if (failed)
        return;
    if (!ready) {
        if (!init()) {
            failed = true;
            return;
        }
        ready = true;
    }
    if (!appletMainLoop())                      /* HOME's « close » while the programs are made */
        exit(0);
    ImGuiIO &io = ImGui::GetIO();
    io.DeltaTime = 1.0f / 60.0f;
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(W / 2, H / 2), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(640, 0), ImGuiCond_Always);
    ImGui::Begin("##shaders", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoInputs);
    ImGui::TextUnformatted("Loading shaders...");
    char label[32];
    snprintf(label, sizeof label, "%d / %d", done, total);
    ImGui::ProgressBar(total ? float(done) / float(total) : 1.0f, ImVec2(-1, 34), label);
    ImGui::TextDisabled("Compiling shaders, please wait...");
    ImGui::End();
    ImGui::Render();
    draw(ImGui::GetDrawData());
}

/* the screens' resources freed, before the game draws */
extern "C" void sr2_ui_done(void)
{
    if (ready) {
        glDeleteTextures(1, &atlas);
        glDeleteProgram(prog);
        ImGui::DestroyContext();
        ready = false;
    }
}

namespace {

uint64_t now_us()
{
    return armTicksToNs(armGetSystemTick()) / 1000u;
}

/* the system's messages while the screen is shown: HOME's « close » ends the application */
void system_messages()
{
    if (!appletMainLoop())
        exit(0);
}

/* the pad's buttons pressed since the last frame; a direction held repeats (owner, 2026-11-23: a
 * click changes a value at once, a held key keeps changing it): after 400 ms, every 80 ms, every
 * 30 ms once held 1.5 s. A key held when the screen opened does not repeat until pressed again. */
uint64_t pressed()
{
    static uint64_t last = ~0ull, fresh;
    static uint64_t since[4], next[4];
    static const uint64_t dir[4] = { HidNpadButton_Up, HidNpadButton_Down, HidNpadButton_Left, HidNpadButton_Right };
    uint64_t b = 0;
    for (int i = 0; i < 2; i++) {               /* either player, as the game reads them (a Joy-Con sideways turned) */
        HidAnalogStickState l, r;
        b |= sr2_nx_pad_read(i, 1, &l, &r);
        if (l.y > 20000) b |= HidNpadButton_Up; /* the left stick as the d-pad (up is positive here) */
        if (l.y < -20000) b |= HidNpadButton_Down;
        if (l.x < -20000) b |= HidNpadButton_Left;
        if (l.x > 20000) b |= HidNpadButton_Right;
    }
    uint64_t now = b & ~last;
    const uint64_t t = now_us();
    for (int i = 0; i < 4; i++) {
        const uint64_t d = dir[i];
        if (!(b & d)) {
            fresh &= ~d;
            continue;
        }
        if (now & d) {
            fresh |= d, since[i] = t, next[i] = t + 400000;
        } else if ((fresh & d) && t >= next[i]) {
            now |= d;
            next[i] = t + (t - since[i] > 1500000 ? 30000 : 80000);
        }
    }
    last = b;
    return now;
}

void value_text(int i, char *out, size_t n)
{
    const sr2_gfx_opt &o = sr2_gfx_opts[i];
    const int v = sr2_gfx_val[i];
    if (!strcmp(o.key, "msaa"))
        snprintf(out, n, v == 1 ? "FXAA" : v ? "MSAA %dx" : "Off", v);
    else if (!strcmp(o.key, "mipmaps"))
        snprintf(out, n, "%s", v == 2 ? "Trilinear" : v == 1 ? "Nearest level" : "Off");
    else if (!strcmp(o.key, "aniso") || !strcmp(o.key, "obj_view"))
        snprintf(out, n, "%s", v ? "On" : "Off");
    else if (!strcmp(o.key, "mip_bias"))
        snprintf(out, n, "%d", v);
    else
        snprintf(out, n, "%d %s", v, o.unit);
}

/* one row drawn, highlighted when it is the cursor's */
void row(const char *text, bool cur, const char *value = nullptr)
{
    const ImVec4 on(1.0f, 0.82f, 0.25f, 1.0f), off(0.85f, 0.85f, 0.85f, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_Text, cur ? on : off);
    ImGui::Text("%s %s", cur ? ">" : " ", text);
    if (value) {
        ImGui::SameLine(410);
        ImGui::Text(cur ? "<  %s  >" : "   %s", value);
    }
    ImGui::PopStyleColor();
}
} // namespace

/* The start screen (the release): « Enhanced » (first, the default), « Classic », « Enhanced
 * options »; A chooses (the Switch's confirm, on the right), the remembered choice under the cursor
 * at once (one press goes on). The options page: up and down a row, left and right its value, B (or
 * « Back ») returns, X (the top button, the Vita's Triangle) the defaults. The choice is written to
 * graphics.txt. */
extern "C" void sr2_ui_start_menu(void)
{
    if (failed)
        return;
    if (!ready) {
        if (!init()) {
            failed = true;
            return;
        }
        ready = true;
    }
    sr2_gfx_load();
    int page = 0, cur = sr2_gfx_enhanced ? 0 : 1, ocur = 0;
    pressed();                                  /* what is held at start does not count */
    /* at most 60 frames a second, whatever options.txt's vsync says (owner, 2026-12-05): with
     * vsync=0 the menu redrew as fast as the GPU went, the console busy and warm for a still picture */
    const uint64_t frame_us = 16667;
    uint64_t next = now_us();
    for (;;) {
        system_messages();
        const uint64_t now = now_us();
        if (now < next)
            svcSleepThread(int64_t(next - now) * 1000);
        next = (now > next + frame_us ? now : next) + frame_us;   /* a late frame does not make the next ones hurry */
        const uint64_t b = pressed();
        if (page == 0) {
            if (b & HidNpadButton_Up) cur = (cur + 2) % 3;
            if (b & HidNpadButton_Down) cur = (cur + 1) % 3;
            if (b & HidNpadButton_A) {
                if (cur == 2)
                    page = 1, ocur = 0;
                else {
                    sr2_gfx_enhanced = cur == 0;
                    sr2_gfx_save();
                    break;
                }
            }
        } else {
            const int rows = SR2_GFX_N + 1;     /* the options, then « Back » */
            if (b & HidNpadButton_Up) ocur = (ocur + rows - 1) % rows;
            if (b & HidNpadButton_Down) ocur = (ocur + 1) % rows;
            if (ocur < SR2_GFX_N && (b & (HidNpadButton_Left | HidNpadButton_Right))) {
                const sr2_gfx_opt &o = sr2_gfx_opts[ocur];
                int v = sr2_gfx_val[ocur] + ((b & HidNpadButton_Right) ? o.step : -o.step);
                if (!strcmp(o.key, "msaa") && v == 3)   /* Off, FXAA, MSAA 2x, MSAA 4x */
                    v += (b & HidNpadButton_Right) ? 1 : -1;
                sr2_gfx_val[ocur] = v < o.lo ? o.lo : v > o.hi ? o.hi : v;
            }
            if (b & HidNpadButton_X)
                sr2_gfx_defaults();
            if ((b & HidNpadButton_B) || ((b & HidNpadButton_A) && ocur == SR2_GFX_N))
                page = 0, cur = 2;
        }
        ImGuiIO &io = ImGui::GetIO();
        io.DeltaTime = 1.0f / 60.0f;
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(W / 2, H / 2), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(page ? 640 : 400, 0), ImGuiCond_Always);
        ImGui::Begin("##graphics", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_NoInputs);
        ImGui::SetWindowFontScale(0.72f);       /* smaller than the shaders' bar (owner) */
        if (page == 0) {
            ImGui::TextUnformatted("Graphics");
            ImGui::Separator();
            row("Enhanced", cur == 0);
            row("Classic", cur == 1);
            row("Enhanced options", cur == 2);
        } else {
            ImGui::TextUnformatted("Enhanced options");
            ImGui::TextDisabled("X: reset to defaults");
            ImGui::Separator();
            for (int i = 0; i < SR2_GFX_N; i++) {
                char v[32];
                value_text(i, v, sizeof v);
                row(sr2_gfx_opts[i].label, ocur == i, v);
            }
            row("Back", ocur == SR2_GFX_N);
        }
        ImGui::End();
        ImGui::Render();
        draw(ImGui::GetDrawData());
    }
}
