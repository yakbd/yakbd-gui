# Windows-only third-party sources, each at one commit (GitHub source archives, SHA-256 checked).
# QWindowKit (Apache-2.0): the editor's own title bar and Mica; built into the editor (static) by CMakeLists.txt.
set(QWINDOWKIT_COMMIT "a5728ca73d3b0d25a622e6f96130a8ec9ac3a875")
set(QWINDOWKIT_URL "https://github.com/stdware/qwindowkit/archive/${QWINDOWKIT_COMMIT}.tar.gz")
set(QWINDOWKIT_SHA256 "52690fa18c8ba04054f3ec728af33807821cfe45c3d9abf75e770d769687acea")
# WinUI3Style (LGPL-2.1): the "winui3" widget style, its own plugin (styles/qwinui3style.dll), never linked into the
# editor; tools/winui3style.cmake builds it.
set(WINUI3STYLE_COMMIT "fbb721f04cb57b35d8e8f744e786a88fcc8571ea")
set(WINUI3STYLE_URL "https://github.com/JulienMaille/WinUI3Style/archive/${WINUI3STYLE_COMMIT}.tar.gz")
set(WINUI3STYLE_SHA256 "3b9d9b556c34a8c63d18be92af920102d34560ebf8499220f1086fa16fbfd4a1")
