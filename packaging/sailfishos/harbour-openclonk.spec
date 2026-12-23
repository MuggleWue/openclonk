# The app is built by tools/sailfishos/build.sh, which puts everything into
# %%{payload} and defines %%{app_version}. This file only makes a package of it.

Name:       harbour-openclonk
Summary:    Multiplayer action game about mining, settling and fast-paced melees
Version:    %{app_version}
Release:    1
Group:      Amusements/Games
License:    ISC and CC-BY and CC0 and LGPLv2+
URL:        https://github.com/MuggleWue/openclonk
# The version of libstdc++ that rpmbuild finds keeps releases before SailfishOS 5.1 out.
# The rules of the Jolla Store do not allow a dependency on sailfish-version.

# For another processor than the one of this computer
%global debug_package %{nil}
%global __os_install_post %{nil}
%global _build_id_links none
# OpenAL Soft is only for this app
%global __provides_exclude_from ^%{_datadir}/%{name}/lib/
%global __requires_exclude ^libopenal\\.so

%define _binary_payload w6.gzdio

%description
Clonk is a multiplayer game in which you control small, witty and nimble
humans. The game is mainly about mining, settling and fast-paced melees.

%install
cp -a %{payload}/. %{buildroot}/

%files
%defattr(-,root,root,-)
%attr(0755,root,root) %{_bindir}/%{name}
%{_datadir}/%{name}
%{_datadir}/applications/%{name}.desktop
%{_datadir}/icons/hicolor/*/apps/%{name}.png
