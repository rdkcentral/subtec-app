/*****************************************************************************
* If not stated otherwise in this file or this component's LICENSE file the
* following copyright and licenses apply:
*
* Copyright 2021 Liberty Global Service B.V.
*
* Licensed under the Apache License, Version 2.0 (the "License");
* you may not use this file except in compliance with the License.
* You may obtain a copy of the License at
*
* http://www.apache.org/licenses/LICENSE-2.0
*
* Unless required by applicable law or agreed to in writing, software
* distributed under the License is distributed on an "AS IS" BASIS,
* WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
* See the License for the specific language governing permissions and
* limitations under the License.
*****************************************************************************/


#include "WaylandBackendEgl.hpp"

#include <subttxrend/common/Logger.hpp>

#include "Pixel.hpp"
#include "Pixmap.hpp"
#ifdef USE_UPSTREAM_WAYLAND
#include <EGL/eglext.h>
#endif

namespace subttxrend
{
namespace gfx
{

namespace
{

subttxrend::common::Logger g_logger("Gfx", "WaylandBackendEgl");

GLchar VERTEX_SHADER_SOURCE[] = ""
        "attribute vec4 aPosition; \n"
        "attribute vec2 aTexCoordinate; \n"
        "varying vec2 vTexCoordinate; \n"
        "void main() \n"
        "{ \n"
        " vTexCoordinate = aTexCoordinate; \n"
        " gl_Position = aPosition; \n"
        "} \n";

// The shader swaps pixel format from BGRA (little endian ARGB) to RGBA.
// Textures hold straight alpha; colours are premultiplied before compositing
// windows (text over window background) over the optional background image.
GLchar FRAGMENT_SHADER_SOURCE[] = ""
        "precision mediump float; \n"
        "uniform sampler2D uTexture; \n"
        "uniform sampler2D uBgTexture; \n"
        "uniform sampler2D uImageTexture; \n"
        "uniform float uImageEnabled; \n"
        "varying vec2 vTexCoordinate; \n"
        "void main() \n"
        "{ \n"
        " vec4 textColor = texture2D( uTexture, vTexCoordinate ).bgra; \n"
        " vec4 backgroundColor = texture2D( uBgTexture, vTexCoordinate ).bgra; \n"
        " vec4 imageColor = texture2D( uImageTexture, vTexCoordinate ).bgra; \n"
        " textColor.rgb *= textColor.a; \n"
        " backgroundColor.rgb *= backgroundColor.a; \n"
        " imageColor.rgb *= imageColor.a; \n"
        " vec4 windowColor = textColor + backgroundColor*(1.0-textColor.a); \n"
        " gl_FragColor = windowColor + imageColor*(1.0-windowColor.a) * uImageEnabled; \n"
        "} \n";

const int TEXT_TEXTURE = 0;
const int BACKGROUND_TEXTURE = 1;
const int IMAGE_TEXTURE_UNIT = 2;
} // namespace <anonymous>

//------------------------------------------

const Size WaylandBackendEgl::DEFAULT_SIZE(720, 480);

WaylandBackendEgl::WaylandBackendEgl(BackendListener* listener) :
        WaylandBackend(listener),
        m_eglContext(nullptr),
        m_eglDisplay(nullptr),
        m_eglWindow(nullptr),
        m_eglSurface(nullptr),
        m_textureUniformHandle(-1),
        m_textureBgUniformHandle(-1),
        m_textureImageUniformHandle(-1),
        m_imageEnabledUniformHandle(-1),
        m_positionAttribHandle(-1),
        m_textureCoordinateHandle(-1),
        m_clearBufferSize(0),
        m_clearBuffer()
{
    // noop
}

WaylandBackendEgl::~WaylandBackendEgl()
{
    logRenderStats("shutdown");

    if (!eglMakeCurrent(m_eglDisplay, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT))
    {
        g_logger.error("%s - cannot set current EGL context (%d)", __func__,
                eglGetError());
    }
    if(m_eglContext)
    {
        eglDestroyContext(m_eglDisplay, m_eglContext);
    }
    if(m_eglSurface)
    {
        eglDestroySurface(m_eglDisplay, m_eglSurface);
    }
    if(m_eglWindow)
    {
        wl_egl_window_destroy(m_eglWindow);
    }
    if(eglTerminate(m_eglDisplay) == EGL_FALSE)
    {
         g_logger.error("%s - Failed to terminate egl display (%d)", __func__,
                eglGetError());
    }
    eglReleaseThread();
}

bool WaylandBackendEgl::initRendering()
{
    // TODO: create wayland wrappers

#define WITH_MULTISAMPLING

    static const EGLint configAttributes[] =
    {
    EGL_RED_SIZE, 8,
    EGL_GREEN_SIZE, 8,
    EGL_BLUE_SIZE, 8,
    EGL_ALPHA_SIZE, 8,
#ifdef WITH_MULTISAMPLING
            EGL_SAMPLE_BUFFERS, 1,
            EGL_SAMPLES, 2,
#endif /*WITH_MULTISAMPLING*/
            EGL_NONE };

    static const EGLint contextAttributes[] =
    {
    EGL_CONTEXT_CLIENT_VERSION, 2,
    EGL_NONE };

    EGLConfig config = nullptr;
    EGLint numConfig = 0;

    g_logger.trace("%s", __func__);

#ifdef USE_UPSTREAM_WAYLAND
#ifdef EGL_PLATFORM_WAYLAND_EXT
    PFNEGLGETPLATFORMDISPLAYEXTPROC eglGetPlatformDisplayEXT = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(eglGetProcAddress("eglGetPlatformDisplayEXT"));
    if (eglGetPlatformDisplayEXT)
        m_eglDisplay = eglGetPlatformDisplayEXT(EGL_PLATFORM_WAYLAND_EXT, getDisplay()->getNativeObject(), nullptr);
    else
#endif
#endif
    if (!m_eglDisplay)
    {
        m_eglDisplay = eglGetDisplay(getDisplay()->getNativeObject());
    }

    if (!m_eglDisplay)
    {
        g_logger.error("%s - cannot get EGL display (%d)", __func__,
                eglGetError());
        return false;
    }

    EGLint eglVersionMajor = 0;
    EGLint eglVersionMinor = 0;
    if (!eglInitialize(m_eglDisplay, &eglVersionMajor, &eglVersionMinor))
    {
        g_logger.error("%s - cannot initialize EGL (%d)", __func__,
                eglGetError());
        return false;
    }

    g_logger.trace("%s - EGL initialized %d.%d", __func__, eglVersionMajor,
            eglVersionMinor);

    if (!eglBindAPI(EGL_OPENGL_ES_API))
    {
        g_logger.error("%s - cannot bind EGL API (%d)", __func__,
                eglGetError());
        return false;
    }

    if (!eglChooseConfig(m_eglDisplay, configAttributes, &config, 1,
            &numConfig))
    {
        g_logger.error("%s - cannot choose EGL config (%d)", __func__,
                eglGetError());
        return false;
    }

    m_eglContext = eglCreateContext(m_eglDisplay, config, EGL_NO_CONTEXT,
            contextAttributes);
    if (!m_eglContext)
    {
        g_logger.error("%s - cannot create EGL context (%d)", __func__,
                eglGetError());
        return false;
    }

    EGLint clientVersion = 0;
    if (!eglQueryContext(m_eglDisplay, m_eglContext, EGL_CONTEXT_CLIENT_VERSION,
            &clientVersion))
    {
        g_logger.error("%s - cannot query client version", __func__);
        return false;
    }

    g_logger.trace("%s - EGL client version: %d", __func__, clientVersion);

    if ((m_initialSize.m_w == 0) && (m_initialSize.m_h == 0))
    {
        m_initialSize = DEFAULT_SIZE;
    }

    g_logger.trace("%s - creating EGL wayland window of size 720, actual size %dx%d", __func__,
            m_initialSize.m_w, m_initialSize.m_h);

    m_eglWindow = wl_egl_window_create(getSurface()->getNativeObject(),
            1280, 720);
    if (!m_eglWindow)
    {
        g_logger.error("%s - cannot create EGL wayland window", __func__);
        return false;
    }

    m_eglSurface = eglCreateWindowSurface(m_eglDisplay, config, m_eglWindow,
    NULL);
    if (!m_eglSurface)
    {
        g_logger.error("%s - cannot create EGL window surface (%d)", __func__,
                eglGetError());
        return false;
    }

    if (!eglMakeCurrent(m_eglDisplay, m_eglSurface, m_eglSurface, m_eglContext))
    {
        g_logger.error("%s - cannot set current EGL context (%d)", __func__,
                eglGetError());
        return false;
    }

    m_program = std::move(linkShaderProgram());
    if (!m_program)
    {
        g_logger.error("%s - cannot init GL program", __func__);
        return false;
    }

    glUseProgram(m_program.get());

    m_textureUniformHandle = glGetUniformLocation(m_program.get(), "uTexture");
    m_textureBgUniformHandle = glGetUniformLocation(m_program.get(), "uBgTexture");
    m_textureImageUniformHandle = glGetUniformLocation(m_program.get(), "uImageTexture");
    m_imageEnabledUniformHandle = glGetUniformLocation(m_program.get(), "uImageEnabled");
    m_positionAttribHandle = glGetAttribLocation(m_program.get(), "aPosition");
    m_textureCoordinateHandle = glGetAttribLocation(m_program.get(),
            "aTexCoordinate");

    g_logger.trace("%s - Handles: texsampler=%d position=%d texcoords=%d",
            __func__, m_textureUniformHandle, m_positionAttribHandle,
            m_textureCoordinateHandle);

    glDisable(GL_DEPTH_TEST);

    g_logger.trace("%s - finished with success", __func__);

    return true;
}

bool WaylandBackendEgl::checkRequiredInterfaces() const
{
    // no extra interfaces needed
    return true;
}

void WaylandBackendEgl::currentOutputModeChanged(const Size& size)
{
    if ((m_initialSize.m_w == 0) && (m_initialSize.m_h == 0))
    {
        g_logger.trace("%s - initial size set to %dx%d", __func__, size.m_w,
                size.m_h);

        m_initialSize = size;
    }
}

void WaylandBackendEgl::surfaceResizeRequested(const Size& size)
{
    if (m_eglWindow)
    {
        g_logger.trace("%s - resizing window to 720, actual size %dx%d", __func__, size.m_w,
                size.m_h);

        wl_egl_window_resize(m_eglWindow, 1280, 720, 0, 0);
    }

    getListener()->onPreferredSize(size);
}

bool WaylandBackendEgl::prepareTexture(const Size& contentSize, int textureId)
{
    auto& texPtr = m_textures[textureId];
    auto& textureSize = m_textureSizes[textureId];
    if (!texPtr)
    {
        texPtr = glcpp::TexturePtr(glcpp::GlUtils::glGenTexture());
        if (!texPtr)
        {
            g_logger.error("%s - texture not created, error=%d", __func__,
                    glGetError());
            return false;
        }
    }

    if ((textureSize.m_w < contentSize.m_w)
            || (textureSize.m_h < contentSize.m_h))
    {
        // need to resize the texture
        glActiveTexture(GL_TEXTURE0 + textureId);
        glBindTexture(GL_TEXTURE_2D, texPtr.get());

        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        // try to use integer size first
        glGetError(); // clear error
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, contentSize.m_w,
                contentSize.m_h, 0, GL_RGBA /*GL_BGRA*/,
                GL_UNSIGNED_BYTE /*GL_UNSIGNED_INT_8_8_8_8_REV*/, nullptr);
        ++m_textureAllocationCalls;
            
        if (glGetError() == GL_NO_ERROR)
        {
            textureSize = contentSize;

            g_logger.trace("%s - texture of size %dx%d created", __func__,
                    contentSize.m_w, contentSize.m_h);
            return true;
        }
        else
        {
            g_logger.info("%s - texture init to size: %dx%d failed", __func__,
                    contentSize.m_w, contentSize.m_h);
        }

        return false;
    }

    return true;
}

bool WaylandBackendEgl::drawOnTexture(const Size& contentSize)
{
    g_logger.trace("%s", __func__);

    class TextureRenderer : public BackendWindowEnumerator
    {
    public:
        TextureRenderer(const std::array<glcpp::TexturePtr, 2>& textures,
                        const std::array<Size, 2>& textureSizes,
                        std::uint64_t& fullUploadCalls,
                        std::uint64_t& fullUploadBytes,
                        std::uint64_t& subUploadCalls,
                        std::uint64_t& subUploadBytes) :
                m_textures(textures),
                m_textureSizes(textureSizes),
                m_fullUploadCalls(fullUploadCalls),
                m_fullUploadBytes(fullUploadBytes),
                m_subUploadCalls(subUploadCalls),
                m_subUploadBytes(subUploadBytes)
        {
            // noop
        }

        virtual void processWindow(const Pixmap& pixmap) override
        {
            drawPixmapOnTexture(pixmap, TEXT_TEXTURE);
        }
#if BACKEND_TYPE == 2
        virtual void processWindow(const Pixmap& pixmap, const Pixmap& bgPixmap) override
        {
            drawPixmapOnTexture(pixmap, TEXT_TEXTURE);
            drawPixmapOnTexture(bgPixmap, BACKGROUND_TEXTURE);
        }
#endif

    private:
        void drawPixmapOnTexture(const Pixmap& pixmap, int textureId)
        {
            const auto pw = pixmap.getWidth();
            const auto ph = pixmap.getHeight();
            const auto& textureSize = m_textureSizes[textureId];

            if ((pw > textureSize.m_w) || (ph > textureSize.m_h))
            {
                g_logger.info("%s - pixmap larger than texture, skipping",
                        __func__);
                return;
            }

            glActiveTexture(GL_TEXTURE0 + textureId);
            glBindTexture(GL_TEXTURE_2D, m_textures[textureId].get());

            if ((pw == textureSize.m_w) && (ph == textureSize.m_h))
            {
                glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, pw, ph,
                        GL_RGBA, GL_UNSIGNED_BYTE, pixmap.getLine(0).ptr());
                ++m_subUploadCalls;
                m_subUploadBytes += static_cast<std::uint64_t>(pw) * ph
                        * sizeof(PixelArgb8888);
            }
            else
            {
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA,
                        textureSize.m_w, textureSize.m_h, 0, GL_RGBA,
                        GL_UNSIGNED_BYTE, pixmap.getLine(0).ptr());
                ++m_fullUploadCalls;
                m_fullUploadBytes +=
                        static_cast<std::uint64_t>(textureSize.m_w)
                        * textureSize.m_h * sizeof(PixelArgb8888);
            }

        }
        const std::array<glcpp::TexturePtr, 2>& m_textures;
        const std::array<Size, 2> m_textureSizes;
        std::uint64_t& m_fullUploadCalls;
        std::uint64_t& m_fullUploadBytes;
        std::uint64_t& m_subUploadCalls;
        std::uint64_t& m_subUploadBytes;
    };

    TextureRenderer renderer(m_textures, m_textureSizes,
            m_fullTextureUploadCalls, m_fullTextureUploadBytes,
            m_subTextureUploadCalls, m_subTextureUploadBytes);

    getListener()->enumerateVisibleWindows(renderer);

    return true;
}

bool WaylandBackendEgl::updateImageTexture(const BackgroundImage& background)
{
    if (!background.m_image)
    {
        if (m_imageTexture)
        {
            g_logger.info("%s - background image removed", __func__);
            m_imageTexture.reset();
        }
        m_imageGeneration = background.m_generation;
        m_imageValid = false;
        return false;
    }

    if (background.m_generation == m_imageGeneration)
    {
        return m_imageValid;
    }

    m_imageGeneration = background.m_generation;
    m_imageValid = false;

    const auto& image = *background.m_image;

    g_logger.info("%s - uploading background image %dx%d", __func__,
            image.m_width, image.m_height);

    if (!m_imageTexture)
    {
        m_imageTexture = glcpp::TexturePtr(glcpp::GlUtils::glGenTexture());
        if (!m_imageTexture)
        {
            g_logger.error("%s - texture not created, error=%d", __func__,
                    glGetError());
            return false;
        }
    }

    glActiveTexture(GL_TEXTURE0 + IMAGE_TEXTURE_UNIT);
    glBindTexture(GL_TEXTURE_2D, m_imageTexture.get());

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glGetError(); // clear error

    const auto rowBytes = static_cast<std::uint32_t>(image.m_width) * 4;
    if (image.m_stride == rowBytes)
    {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, image.m_width, image.m_height,
                0, GL_RGBA, GL_UNSIGNED_BYTE, image.m_buffer.data());
    }
    else
    {
        // GLES2 has no GL_UNPACK_ROW_LENGTH, so padded rows are uploaded one by one
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, image.m_width, image.m_height,
                0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        for (std::int32_t y = 0; y < image.m_height; ++y)
        {
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, y, image.m_width, 1, GL_RGBA,
                    GL_UNSIGNED_BYTE, image.m_buffer.data() + y * image.m_stride);
        }
    }

    ++m_previewImageUploadCalls;
    m_previewImageUploadBytes += static_cast<std::uint64_t>(image.m_width)
            * image.m_height * sizeof(PixelArgb8888);

    if (checkForGlError())
    {
        g_logger.error("%s - cannot upload background image of size %dx%d",
                __func__, image.m_width, image.m_height);
        m_imageTexture.reset();
        return false;
    }

    m_imageValid = true;
    return true;
}

void WaylandBackendEgl::drawTexturedObject(const Size& contentSize,
                                           bool drawImage)
{
    g_logger.trace("%s - size=%dx%d image=%d", __func__,
            contentSize.m_w, contentSize.m_h, drawImage);

    if (!m_textures[TEXT_TEXTURE])
    {
        g_logger.info("%s - text texture 0 not available, skipping", __func__);
        return;
    }
    if (!m_textures[BACKGROUND_TEXTURE])
    {
        g_logger.info("%s - background texture not available, skipping", __func__);
        return;
    }
    if (drawImage && !m_imageTexture)
    {
        g_logger.info("%s - image texture not available, skipping", __func__);
        return;
    }

    // 23
    // 14
    // fan: 1 2 3 4 gives 1 2 3 + 1 3 4
    static const GLfloat vVertices[] =
    { -1.0f, -1.0f, 0.0f, -1.0f, +1.0f, 0.0f, +1.0f, +1.0f, 0.0f, +1.0f, -1.0f,
            0.0f, };

    static const GLfloat vTexCoords[] =
    { 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f };

    // Set the viewport
    // TODO ??
    // glViewport(0, 0, 100, 100);

    // Use the program object
    glUseProgram(m_program.get());

    // Set the active texture unit to texture unit 0.
    glActiveTexture(GL_TEXTURE0);

    // Bind the textures to their units.
    glBindTexture(GL_TEXTURE_2D, m_textures[TEXT_TEXTURE].get());

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, m_textures[BACKGROUND_TEXTURE].get());

    glActiveTexture(GL_TEXTURE0 + IMAGE_TEXTURE_UNIT);
    glBindTexture(GL_TEXTURE_2D, m_imageTexture.get());

    // Tell the texture uniform sampler to use this texture in the shader
    // by binding to texture unit 0.
    glUniform1i(m_textureUniformHandle, 0);
    glUniform1i(m_textureBgUniformHandle, 1);
    glUniform1i(m_textureImageUniformHandle, IMAGE_TEXTURE_UNIT);
    glUniform1f(m_imageEnabledUniformHandle, drawImage ? 1.0f : 0.0f);

    // Load the vertex data
    glVertexAttribPointer(m_positionAttribHandle, 3, GL_FLOAT, GL_FALSE, 0,
            vVertices);
    glEnableVertexAttribArray(m_positionAttribHandle);

    glVertexAttribPointer(m_textureCoordinateHandle, 2, GL_FLOAT, GL_FALSE, 0,
            vTexCoords);
    glEnableVertexAttribArray(m_textureCoordinateHandle);

    glDrawArrays(GL_TRIANGLE_FAN, 0, 4);
    ++m_drawCalls;

    (void) checkForGlError();
}

void WaylandBackendEgl::redraw(const waylandcpp::Surface1::Ptr& surface)
{
    static bool visible = false;
    bool visibleChanged = false;

    g_logger.trace("%s", __func__);

    if (!m_eglDisplay)
    {
        g_logger.trace("%s - no display", __func__);
        return;
    }
    if (!m_eglSurface)
    {
        g_logger.trace("%s - no surface", __func__);
        return;
    }

    if (!m_program)
    {
        g_logger.trace("%s - no program", __func__);
        return;
    }

    const bool renderRequested = m_renderRequested.exchange(false);
    ++m_redrawCalls;
    if (renderRequested)
    {
        ++m_renderRequests;
    }

    auto contentSize = calculateContentSize();

    const bool anythingToDraw = (contentSize.m_w > 0) || (contentSize.m_h > 0);
    if (!anythingToDraw)
    {
        ++m_emptyRedrawCalls;
    }

    // The image is kept up to date while hidden, so it shows at once when a window becomes visible.
    // It is only drawn together with visible windows, so it is hidden while subtitles are muted
    // or stopped.
    const bool imageAvailable = updateImageTexture(getListener()->getBackgroundImage());
    const bool imageToDraw = anythingToDraw && imageAvailable;

    // clear with transparent color
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    // render windows
    if (anythingToDraw)
    {
        if(!visible)
        {
            visible = true;
            visibleChanged = true;
        }

        if (renderRequested)
        {
            if (!prepareTexture(contentSize, TEXT_TEXTURE))
            {
                g_logger.error("%s - cannot prepare text texture of size %dx%d",
                        __func__, contentSize.m_w, contentSize.m_h);
                return;
            }
            if (!prepareTexture(contentSize, BACKGROUND_TEXTURE))
            {
                g_logger.error("%s - cannot prepare background texture of size %dx%d",
                        __func__, contentSize.m_w, contentSize.m_h);
                return;
            }

            if (!drawOnTexture(contentSize))
            {
                g_logger.error("%s - cannot draw contents", __func__);
                return;
            }
        }

        drawTexturedObject(contentSize, imageToDraw);
    }
    else
    {
        if(visible)
        {
            visible = false;
            visibleChanged = true;
        }
    }

#if defined(WESTEROS)
   if(visibleChanged)
   {
        g_logger.info("%s - %s", __func__, visible ? "Something to draw, make surface visible" : "Nothing to draw");
        if(visible && getSimpleShell())
        {
            wl_simple_shell_set_visible(getSimpleShell()->getNativeObject(), m_currentSurfaceId, 1);
        }
   }
#endif

    m_frameReady = false;

    ++m_swapCalls;
    if (eglSwapBuffers(m_eglDisplay, m_eglSurface))
    {
        ++m_swapSuccesses;
    }

    if ((m_redrawCalls == 1) || ((m_redrawCalls % 100) == 0))
    {
        logRenderStats("periodic");
    }
}

void WaylandBackendEgl::logRenderStats(const char* reason)
{
    g_logger.info(
            "%s - EGL_RENDER_STATS %s "
            "redrawCalls=%llu emptyRedrawCalls=%llu renderRequests=%llu "
            "textureAllocationCalls=%llu fullTextureUploadCalls=%llu "
            "fullTextureUploadBytes=%llu subTextureUploadCalls=%llu "
            "subTextureUploadBytes=%llu previewImageUploadCalls=%llu "
            "previewImageUploadBytes=%llu drawCalls=%llu swapCalls=%llu "
            "swapSuccesses=%llu swapFailures=%llu",
            __func__, reason,
            static_cast<unsigned long long>(m_redrawCalls),
            static_cast<unsigned long long>(m_emptyRedrawCalls),
            static_cast<unsigned long long>(m_renderRequests),
            static_cast<unsigned long long>(m_textureAllocationCalls),
            static_cast<unsigned long long>(m_fullTextureUploadCalls),
            static_cast<unsigned long long>(m_fullTextureUploadBytes),
            static_cast<unsigned long long>(m_subTextureUploadCalls),
            static_cast<unsigned long long>(m_subTextureUploadBytes),
            static_cast<unsigned long long>(m_previewImageUploadCalls),
            static_cast<unsigned long long>(m_previewImageUploadBytes),
            static_cast<unsigned long long>(m_drawCalls),
            static_cast<unsigned long long>(m_swapCalls),
            static_cast<unsigned long long>(m_swapSuccesses),
            static_cast<unsigned long long>(m_swapCalls - m_swapSuccesses));
}

void WaylandBackendEgl::interfaceAdded(waylandcpp::Registry1::Ptr registry,
                                       uint32_t name,
                                       std::string interface,
                                       uint32_t version)
{
    // noop
}

void WaylandBackendEgl::interfaceRemoved(waylandcpp::Registry1::Ptr registry,
                                         uint32_t name)
{
    // noop
}

bool WaylandBackendEgl::checkForGlError()
{
    auto error = glGetError();

    if (error != GL_NO_ERROR)
    {
        const char* message = nullptr;

        switch (error)
        {
        case GL_INVALID_ENUM:
            message = "GL_INVALID_ENUM";
            break;
        case GL_INVALID_VALUE:
            message = "GL_INVALID_VALUE";
            break;
        case GL_INVALID_OPERATION:
            message = "GL_INVALID_OPERATION";
            break;
        case GL_INVALID_FRAMEBUFFER_OPERATION:
            message = "GL_INVALID_FRAMEBUFFER_OPERATION";
            break;
        case GL_OUT_OF_MEMORY:
            message = "GL_OUT_OF_MEMORY";
            break;
        default:
            message = "unknown";
            break;
        }

        g_logger.error("%s - GL error occurred: %s (%d)", __func__, message,
                error);

        return true;
    }

    return false;
}

glcpp::ShaderPtr WaylandBackendEgl::compileShader(const GLchar* const shaderSrc,
                                                  GLenum type)
{
    glcpp::ShaderPtr shader(glCreateShader(type));
    if (shader)
    {
        glShaderSource(shader.get(), 1, &shaderSrc, NULL);

        glCompileShader(shader.get());

        GLint compiled = 0;
        glGetShaderiv(shader.get(), GL_COMPILE_STATUS, &compiled);
        if (!compiled)
        {
            g_logger.error("%s - cannot compile shader of type=%d", __func__,
                    static_cast<int>(type));

            GLint infoLen = 0;
            glGetShaderiv(shader.get(), GL_INFO_LOG_LENGTH, &infoLen);

            if (infoLen > 1)
            {
                std::unique_ptr<char[]> infoLog(new char[infoLen]);

                glGetShaderInfoLog(shader.get(), infoLen, NULL, infoLog.get());

                g_logger.error("%s - Error compiling shader: %s", __func__,
                        infoLog.get());
            }

            shader.reset();
        }
    }
    else
    {
        g_logger.error("%s - cannot create shader of type=%d", __func__,
                static_cast<int>(type));
    }

    if (checkForGlError())
    {
        shader.reset();
    }

    return std::move(shader);
}

glcpp::ProgramPtr WaylandBackendEgl::linkShaderProgram()
{
    auto vertexShader = compileShader(VERTEX_SHADER_SOURCE, GL_VERTEX_SHADER);
    if (!vertexShader)
    {
        g_logger.error("%s - cannot load vertex shader", __func__);
        return nullptr;
    }

    auto fragmentShader = compileShader(FRAGMENT_SHADER_SOURCE,
    GL_FRAGMENT_SHADER);
    if (!fragmentShader)
    {
        g_logger.error("%s - cannot load fragment shader", __func__);
        return nullptr;
    }

    // Create the program object
    glcpp::ProgramPtr program(glCreateProgram());
    if (program)
    {
        glAttachShader(program.get(), vertexShader.get());
        glAttachShader(program.get(), fragmentShader.get());

        glLinkProgram(program.get());

        GLint linked = 0;
        glGetProgramiv(program.get(), GL_LINK_STATUS, &linked);
        if (!linked)
        {
            g_logger.error("%s - program link failed", __func__);

            GLint infoLen = 0;
            glGetProgramiv(program.get(), GL_INFO_LOG_LENGTH, &infoLen);

            if (infoLen > 1)
            {
                std::unique_ptr<char[]> infoLog(new char[infoLen]);

                glGetProgramInfoLog(program.get(), infoLen, NULL,
                        infoLog.get());
                g_logger.error("%s - Error linking program: %s", __func__,
                        infoLog.get());
            }

            program.reset();
        }
    }
    else
    {
        g_logger.error("%s - cannot create program", __func__);
    }

    if (checkForGlError())
    {
        program.reset();
    }

    return std::move(program);
}

} // namespace gfx
} // namespace subttxrend
