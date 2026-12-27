@echo off
cd /d C:\work\webp
perl unpack.pl src.pack src
cd src\group
call bldmake bldfiles
call abld build gcce urel 2>&1
call abld test build gcce urel 2>&1
cd ..\sis
set SDKTOOLS=C:\S60\devices\S60_5th_Edition_SDK_v1.0\epoc32\tools
if exist webpcodec.sis del webpcodec.sis
%SDKTOOLS%\makesis webpcodec.pkg webpcodec.sis
