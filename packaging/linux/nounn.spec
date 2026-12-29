# Build with build-rpm.sh, which defines nounn_version, nounn_bins and nounn_packaging.
%global debug_package %{nil}
# stage.py already stripped the programs. Stripping again after patchelf can corrupt them.
%global __os_install_post %{nil}
# The private wgpu library is neither offered to nor expected from other packages.
%global __provides_exclude_from ^%{_prefix}/lib/nounn/.*$
%global __requires_exclude ^libwgpu_native\\.so.*$

Name:           nounn
Version:        %{nounn_version}
Release:        1%{?dist}
Summary:        Local push-to-talk dictation
Packager:       Nounn packagers <packaging@nounn.invalid>
License:        MIT AND Apache-2.0 AND BSD-3-Clause AND MIT-0 AND Unicode-DFS-2016
ExclusiveArch:  x86_64
BuildRequires:  binutils
BuildRequires:  patchelf
BuildRequires:  python3

Requires:       curl
Requires:       wl-clipboard
# Loaded at run time by miniaudio and wgpu, so rpm cannot detect them.
Requires:       (pulseaudio-libs%{?_isa} or alsa-lib%{?_isa})
Requires:       vulkan-loader%{?_isa}
Requires:       hicolor-icon-theme
Recommends:     mesa-vulkan-drivers
# secret-tool, which keeps the polish key in the keyring.
Recommends:     libsecret
Recommends:     wtype
# History copies through one of these on X11.
Recommends:     (xclip or xsel)
Recommends:     xdg-desktop-portal
Recommends:     ydotool

%description
Hold a key, speak, and the text lands in the focused app.
Speech recognition runs on this computer.

%install
python3 %{nounn_packaging}/stage.py %{nounn_bins} %{buildroot}

%files
%license %{_datadir}/licenses/nounn
%{_bindir}/nounn
%{_bindir}/nounn-keys
%{_bindir}/nounn-asr
%{_bindir}/nounn-whisper
%{_bindir}/nounn-qwen-asr
%{_bindir}/nounn-ui
%{_prefix}/lib/nounn
%{_prefix}/lib/systemd/user/nounn.service
%{_datadir}/nounn
%{_datadir}/applications/nounn.desktop
%{_datadir}/icons/hicolor/scalable/apps/nounn.svg
