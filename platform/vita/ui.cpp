/* ui.cpp — the PS Vita's own screens, drawn with Dear ImGui (extern/imgui,
 * MIT, fetched by scripts/setup_vita.py; THIRD_PARTY.md) through vitaGL on
 * the display: for now the progress of the drawing programs made at a first
 * start (gfx_gl.c's gfxgl_compile_all). Our own small renderer: one program
 * (positions, texture coordinates, colours), the font atlas as a texture,
 * each command's triangles in its clip rectangle. Called before the game's
 * render thread starts, on the thread that made vitaGL's context. */
#include <cstdio>
#include <cstdint>
#include <vitaGL.h>
#include "imgui.h"

extern "C" const char *gl_host_shader_head(void);  /* hal_vita.c */

namespace {
const float W = 960.0f, H = 544.0f;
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
    io.BackendRendererName = "sr2_vitagl";
    io.DisplaySize = ImVec2(W, H);
    ImFontConfig font;
    font.SizePixels = 26;
    io.Fonts->AddFontDefault(&font);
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
    glViewport(0, 0, int(W), int(H));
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
            const int x0 = int(cmd.ClipRect.x), y0 = int(cmd.ClipRect.y), x1 = int(cmd.ClipRect.z), y1 = int(cmd.ClipRect.w);
            if (x1 <= x0 || y1 <= y0)
                continue;
            glScissor(x0, int(H) - y1, x1 - x0, y1 - y0);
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
    vglSwapBuffers(GL_FALSE);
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
    ImGui::TextDisabled("Done once, at the first start (or after an update).");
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
