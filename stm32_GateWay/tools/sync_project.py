"""Reapply application hooks and Keil source groups after CubeMX regeneration."""
from pathlib import Path
import re
import shutil
import xml.etree.ElementTree as ET

ROOT=Path(__file__).resolve().parents[1]
def hook(path, section, body):
    p=ROOT/path
    s=p.read_text(encoding='utf-8')
    pattern=r'(/\* USER CODE BEGIN '+re.escape(section)+r' \*/).*?(/\* USER CODE END '+re.escape(section)+r' \*/)'
    s,n=re.subn(pattern,lambda m:m[1]+'\n'+body+'\n'+m[2],s,flags=re.S)
    if n!=1: raise RuntimeError(f'Hook not found {path}: {section}')
    p.write_text(s,encoding='utf-8')

hook('Core/Src/freertos.c','Includes','#include "gateway.h"')
hook('Core/Src/freertos.c','RTOS_THREADS','Gateway_Init();')
hook('Core/Src/freertos.c','StartDefaultTask','(void)argument;\nosThreadExit();')
hook('Core/Inc/FreeRTOSConfig.h','1',
     'extern void Gw_AssertAt(const char *file, unsigned line);\n'
     '#define configASSERT(x) do { if ((x) == 0) { Gw_AssertAt(__FILE__, __LINE__); } } while (0)')
hook('Core/Inc/FreeRTOSConfig.h','Defines',
     '#define configUSE_TIME_SLICING 1\n'
     '#define configCHECK_FOR_STACK_OVERFLOW 2\n'
     '#define configUSE_MALLOC_FAILED_HOOK 1')
# Default generated fault code spins forever; use a deterministic CPU reset instead.
hook('Core/Inc/main.h','EFP','void Gw_Reset(uint16_t reason);')
hook('Core/Src/main.c','Error_Handler_Debug','Gw_Reset(9);')
hook('Core/Src/main.c','WHILE','while (1)\n  {')
hook('Core/Src/main.c','3','Gw_Reset(10); /* Scheduler unexpectedly returned. */\n  }')
hook('Core/Src/stm32f1xx_it.c','NonMaskableInt_IRQn 1','Gw_Reset(8);')
for section,reason in [('W1_HardFault_IRQn 0',4),('W1_MemoryManagement_IRQn 0',6),
                       ('W1_BusFault_IRQn 0',5),('W1_UsageFault_IRQn 0',7)]:
    hook('Core/Src/stm32f1xx_it.c',section,f'Gw_Reset({reason});')
# Conservative common read/write LCD timing (id reads need longer than writes).
hook('Core/Src/fsmc.c','FSMC_Init 1','/* Timing below is CubeMX-owned; see gateway.ioc. */')

secret=ROOT/'App/Inc/gateway_secrets.h'
if not secret.exists():shutil.copyfile(ROOT/'App/Inc/gateway_secrets.example.h',secret)
proj=ROOT/'MDK-ARM/gateway.uvprojx'
tree=ET.parse(proj);root=tree.getroot()
for target in root.findall('./Targets/Target'):
    # This gateway uses the user's DAPLink probe, exposed as CMSIS-DAP in Keil.
    for selector in ['.//DebugOption/TargetDlls/Driver','.//Utilities/Flash2']:
        driver=target.find(selector)
        if driver is not None:driver.text='BIN\\CMSIS_AGDI.dll'
    selection=target.find('.//Utilities/Flash1/DriverSelection')
    if selection is not None:selection.text='4108'
    c=target.find('.//Cads/VariousControls/IncludePath')
    paths=(c.text or '').split(';')
    if '..\\App\\Inc' not in paths: paths.append('..\\App\\Inc')
    c.text=';'.join(paths)
    for tag,value in [('uAC6','0'),('CreateHexFile','1')]:
        element=target.find('.//'+tag)
        if element is not None:element.text=value
    c99=target.find('.//Cads/uC99')
    if c99 is not None:c99.text='1'
    defines=target.find('.//Cads/VariousControls/Define')
    values=(defines.text or '').split(',')
    values=[v for v in values if v!='HAL_TIM_MODULE_ENABLED']
    defines.text=','.join(values)
    groups=target.find('Groups')
    for group in list(groups):
        if group.findtext('GroupName')=='Gateway App':groups.remove(group)
    group=ET.SubElement(groups,'Group');ET.SubElement(group,'GroupName').text='Gateway App';files=ET.SubElement(group,'Files')
    for source in sorted((ROOT/'App/Src').glob('*.c')):
        f=ET.SubElement(files,'File');ET.SubElement(f,'FileName').text=source.name;ET.SubElement(f,'FileType').text='1';ET.SubElement(f,'FilePath').text='..\\App\\Src\\'+source.name
ET.indent(tree,space='  ');tree.write(proj,encoding='utf-8',xml_declaration=True)
print('Application hooks and Keil groups synchronized')
