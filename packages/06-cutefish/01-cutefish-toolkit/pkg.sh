PKG_NAME="cutefish-toolkit"
PKG_VER="bromelia"
PKG_LOCAL_SRC="bromelia/toolkit"
build() {
    export PATH="$PATH:$STAGE_DIR/usr/bin"
    ./scripts/fetch-skia.sh
    sed -i '1i #include <cstdio>' third_party/skia/src/gpu/ganesh/gl/GrGLInterfaceAutogen.cpp
    sed -i 's|SkDEBUGF("%s:%d GrGLInterface::validate() failed.\\n", __FILE__, __LINE__);|fprintf(stderr, "%s:%d GrGLInterface::validate() failed.\\n", __FILE__, __LINE__);|' \
        third_party/skia/src/gpu/ganesh/gl/GrGLInterfaceAutogen.cpp
    sed -i "s|\"extra_cflags = \[ \\\\\"-Wno-psabi\\\\\" \]\"|\"extra_cflags = [ \\\\\"-Wno-psabi\\\\\", \\\\\"-isystem\\\\\", \\\\\"$STAGE_DIR/usr/include/freetype2\\\\\", \\\\\"-isystem\\\\\", \\\\\"$STAGE_DIR/usr/include/harfbuzz\\\\\", \\\\\"-isystem\\\\\", \\\\\"$STAGE_DIR/usr/include\\\\\" ]\"|" cmake/Skia.cmake
    python3 - <<'PY'
p = "src/gpu/egl_context.cpp"
s = open(p).read()
old = '''    // Skia needs a current context to probe the driver; no window exists yet.
    eglMakeCurrent(m_display, EGL_NO_SURFACE, EGL_NO_SURFACE, m_context);
    const auto glString = [](GLenum name) {
        const GLubyte* value = glGetString(name);
        return std::string(value ? reinterpret_cast<const char*>(value) : "");
    };
    m_programCache = std::make_unique<ProgramCache>(glString(GL_VENDOR) + "\\n" + glString(GL_RENDERER) + "\\n"
                                                    + glString(GL_VERSION));
    GrContextOptions options;
    options.fPersistentCache = m_programCache.get();
    m_skiaContext = GrDirectContexts::MakeGL(makeGLInterface(), options);
    if (!m_skiaContext) {
        fprintf(stderr, "cutefish-toolkit: Skia cannot use the GLES context\\n");
        return false;
    }'''
new = '''    // Skia needs a current context to probe the driver; no window exists yet.
    EGLBoolean mcOk = eglMakeCurrent(m_display, EGL_NO_SURFACE, EGL_NO_SURFACE, m_context);
    EGLint mcErr = eglGetError();
    const auto glString = [](GLenum name) {
        const GLubyte* value = glGetString(name);
        return std::string(value ? reinterpret_cast<const char*>(value) : "");
    };
    std::string vendor = glString(GL_VENDOR);
    std::string renderer = glString(GL_RENDERER);
    std::string version = glString(GL_VERSION);
    m_programCache = std::make_unique<ProgramCache>(vendor + "\\n" + renderer + "\\n" + version);
    GrContextOptions options;
    options.fPersistentCache = m_programCache.get();
    auto iface = makeGLInterface();
    m_skiaContext = GrDirectContexts::MakeGL(iface, options);
    if (!m_skiaContext) {
        fprintf(stderr, "cutefish-toolkit: Skia cannot use the GLES context (makeCurrent=%d err=0x%x iface=%p glErr=0x%x vendor='%s' renderer='%s' version='%s')\\n",
                (int)mcOk, (unsigned)mcErr, (void*)iface.get(), (unsigned)glGetError(),
                vendor.c_str(), renderer.c_str(), version.c_str());
        return false;
    }'''
assert old in s, "old block not found in egl_context.cpp"
open(p, "w").write(s.replace(old, new, 1))
PY
    cmake -B build -G Ninja \
        -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_INSTALL_LIBDIR=lib \
        -DCMAKE_PREFIX_PATH="$STAGE_DIR/usr" \
        -DCMAKE_C_FLAGS="$CFLAGS -isystem $STAGE_DIR/usr/include" \
        -DCMAKE_CXX_FLAGS="$CXXFLAGS -isystem $STAGE_DIR/usr/include" \
        -DCMAKE_EXE_LINKER_FLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -DCMAKE_SHARED_LINKER_FLAGS="-L$STAGE_DIR/usr/lib -Wl,-rpath-link,$STAGE_DIR/usr/lib" \
        -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
    cmake --build build -j"$(nproc)"
    DESTDIR="$DESTDIR" cmake --install build
}
