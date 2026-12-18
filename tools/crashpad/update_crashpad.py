"""Copies the pinned Google Crashpad build into the repository (include/crashpad, lib/<config>/x64/crashpad).

usage: python tools/crashpad/update_crashpad.py <vcpkg root>

Build it first with the vcpkg port pinned below (static libraries, dynamic CRT like VinaText):
    vcpkg install crashpad:x64-windows-static-md

Pinned revision (vcpkg port crashpad 2026-07-02):
    crashpad      https://chromium.googlesource.com/crashpad/crashpad        efdc820b087c20eec9e32cb5e5b1a63dcf73a724
    mini_chromium https://chromium.googlesource.com/chromium/mini_chromium   e5169551c51f3a52eee36b3b03f219cefe380237
Only the client, its database code and crashpad_handler.exe are used; no upload server is configured (doc/dev/crash_reporting.md).
"""
import os
import shutil
import sys

LIBS = ['vcpkg_crashpad_client.lib', 'vcpkg_crashpad_client_common.lib', 'vcpkg_crashpad_util.lib', 'vcpkg_crashpad_base.lib']

def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    installed = os.path.join(sys.argv[1], 'installed', 'x64-windows-static-md')
    root = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
    include = os.path.join(root, 'include', 'crashpad')
    if os.path.isdir(include):
        shutil.rmtree(include)
    shutil.copytree(os.path.join(installed, 'include', 'crashpad'), include)
    for config, src in (('Release', os.path.join(installed, 'lib')), ('Debug', os.path.join(installed, 'debug', 'lib'))):
        out = os.path.join(root, 'lib', config, 'x64', 'crashpad')
        os.makedirs(out, exist_ok=True)
        for lib in LIBS:
            shutil.copy2(os.path.join(src, lib), out)
    # one handler for both configurations: it is a separate process and does not share the CRT with VinaText
    shutil.copy2(os.path.join(installed, 'tools', 'crashpad', 'crashpad_handler.exe'), os.path.join(root, 'lib', 'Release', 'x64', 'crashpad'))
    print('Crashpad copied to', include, 'and lib/<config>/x64/crashpad')

if __name__ == '__main__':
    main()
