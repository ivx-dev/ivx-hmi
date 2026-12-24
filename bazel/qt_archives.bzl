"""Qt 6.12.0 for Linux x86-64 from the Qt installer repository (qt6_6120).

Each archive was checked against the .sha1 Qt publishes beside it; the SHA-256
here is our pin. Package version 6.12.0-0-202609280346, built on RHEL 9.6
(glibc 2.34). qtmultimedia carries Qt's own FFmpeg build.
WebEngine is Qt's extension for 6.12.0, package 6.12.0-0-202607081027; it needs WebChannel and Positioning.
"""

QT_VERSION = "6.12.0"

QT_ARCHIVES = [
    ("https://download.qt.io/online/qtsdkrepository/linux_x64/desktop/qt6_6120/qt6_6120/qt.qt6.6120.addons.qtimageformats.linux_gcc_64/6.12.0-0-202609280346qtimageformats-Linux-RHEL_9_6-GCC-Linux-RHEL_9_6-X86_64.7z", "a94de54e4d4c695bb61d6dc1041f9673c67c6dd5336b4df63da3198da6d1ed09"),
    ("https://download.qt.io/online/qtsdkrepository/linux_x64/desktop/qt6_6120/qt6_6120/qt.qt6.6120.addons.qtmultimedia.linux_gcc_64/6.12.0-0-202609280346qtmultimedia-Linux-RHEL_9_6-GCC-Linux-RHEL_9_6-X86_64.7z", "b6c9b59f045ac2325db66ad7cbf2b39e905e9ff901178c41cafee70a0728071a"),
    ("https://download.qt.io/online/qtsdkrepository/linux_x64/desktop/qt6_6120/qt6_6120/qt.qt6.6120.addons.qtshadertools.linux_gcc_64/6.12.0-0-202609280346qtshadertools-Linux-RHEL_9_6-GCC-Linux-RHEL_9_6-X86_64.7z", "66892450a2baf559b230778f34f879db76d93fdc58b4241522a5d495643f00a5"),
    ("https://download.qt.io/online/qtsdkrepository/linux_x64/desktop/qt6_6120/qt6_6120/qt.qt6.6120.linux_gcc_64/6.12.0-0-202609280346qtbase-Linux-RHEL_9_6-GCC-Linux-RHEL_9_6-X86_64.7z", "943023b929d0c08eafe7341700b5ed7601284410b7afd6093f950be291d1d7cd"),
    ("https://download.qt.io/online/qtsdkrepository/linux_x64/desktop/qt6_6120/qt6_6120/qt.qt6.6120.linux_gcc_64/6.12.0-0-202609280346qtsvg-Linux-RHEL_9_6-GCC-Linux-RHEL_9_6-X86_64.7z", "22a7404505a2883c54556183f19adfff1cdbea30664e34bfd4171180802142e9"),
    ("https://download.qt.io/online/qtsdkrepository/linux_x64/desktop/qt6_6120/qt6_6120/qt.qt6.6120.linux_gcc_64/6.12.0-0-202609280346qtdeclarative-Linux-RHEL_9_6-GCC-Linux-RHEL_9_6-X86_64.7z", "0c719e17ea9fbd37aa615595149dca2578985656433f27bf2846cffe4b687d3e"),
    ("https://download.qt.io/online/qtsdkrepository/linux_x64/desktop/qt6_6120/qt6_6120/qt.qt6.6120.linux_gcc_64/6.12.0-0-202609280346qtwayland-Linux-RHEL_9_6-GCC-Linux-RHEL_9_6-X86_64.7z", "14c0dc4c8147cf9f7f64909b27ae5c9ab2aaa8ad6625bc2248c693c2a327ab5b"),
    ("https://download.qt.io/online/qtsdkrepository/linux_x64/desktop/qt6_6120/qt6_6120/qt.qt6.6120.linux_gcc_64/6.12.0-0-202609280346icu-linux-Rhel8.6-x86_64.7z", "1fdbcd67b1760f3a3f031c64637a9f19992aed2f35aa615e12a468f8c655d4da"),
    ("https://download.qt.io/online/qtsdkrepository/linux_x64/extensions/qtwebengine/6120/x86_64/extensions.qtwebengine.6120.linux_gcc_64/6.12.0-0-202607081027qtwebengine-Linux-RHEL_9_6-GCC-Linux-RHEL_9_6-X86_64.7z", "05c476fcd217d7eab5657d19791849bdff5770acfb87086690c679c7c8c92f84"),
    ("https://download.qt.io/online/qtsdkrepository/linux_x64/desktop/qt6_6120/qt6_6120/qt.qt6.6120.addons.qtwebchannel.linux_gcc_64/6.12.0-0-202609280346qtwebchannel-Linux-RHEL_9_6-GCC-Linux-RHEL_9_6-X86_64.7z", "e82fa970a649ce33a16155efed4abefb211ae8af156bf17ab667175b08187b42"),
    ("https://download.qt.io/online/qtsdkrepository/linux_x64/desktop/qt6_6120/qt6_6120/qt.qt6.6120.addons.qtpositioning.linux_gcc_64/6.12.0-0-202609280346qtpositioning-Linux-RHEL_9_6-GCC-Linux-RHEL_9_6-X86_64.7z", "f49c3db711a80368dc967a0915659211ead6a53077c5019b5928b737250316b6"),
]
