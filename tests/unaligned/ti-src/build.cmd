@echo off
rem build.cmd - rebuilds the TI-built objects of sim6747's unaligned test (..\*.obj) from this folder's sources,
rem with the three cl6x GRIDE is checked against (installed with CCS under C:\ti, off PATH):
rem   t822.obj, t8313.obj, t850.obj   unaligned-ti.c at -O2 by cl6x 8.2.2, 8.3.13 and 8.5.0, prefixed t822_, t8313_, t850_
rem   forms.obj                       forms.asm by cl6x 8.2.2 (the other two assemble it to the same instructions)
rem The objects are kept in the repository: the test runs where no TI compiler is installed.
rem cl6x writes the full path of this folder into each object, so a rebuild elsewhere gives the same instructions
rem (compare with dis6x) but not the same bytes, and git shows the objects as changed.
setlocal
set T822=C:\ti\ccsv7\tools\compiler\ti-cgt-c6000_8.2.2
set T8313=C:\ti\ccs2002\ccs\tools\compiler\ti-cgt-c6000_8.3.13
set T850=C:\ti\ccs2100\ccs\tools\compiler\ti-cgt-c6000_8.5.0.LTS
cd /d "%~dp0"
"%T822%\bin\cl6x.exe" -mv6740 --abi=eabi -O2 -DPFX=t822_ -I"%T822%\include" -c unaligned-ti.c --output_file=..\t822.obj || exit /b 1
"%T8313%\bin\cl6x.exe" -mv6740 --abi=eabi -O2 -DPFX=t8313_ -I"%T8313%\include" -c unaligned-ti.c --output_file=..\t8313.obj || exit /b 1
"%T850%\bin\cl6x.exe" -mv6740 --abi=eabi -O2 -DPFX=t850_ -I"%T850%\include" -c unaligned-ti.c --output_file=..\t850.obj || exit /b 1
"%T822%\bin\cl6x.exe" -mv6740 --abi=eabi -c forms.asm --output_file=..\forms.obj || exit /b 1
