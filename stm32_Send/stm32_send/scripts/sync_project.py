"""Restore USER CODE hooks and Keil user-source groups after CubeMX generation.

Usage: python scripts/sync_project.py
Only Python's standard library is required. Run from any directory.
"""
from pathlib import Path
import re
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parent.parent

def add_to_user_section(source, section, snippet, at_start=False):
    begin = f'/* USER CODE BEGIN {section} */'
    end = f'/* USER CODE END {section} */'
    start = source.index(begin) + len(begin)
    finish = source.index(end, start)
    if at_start:
        body = source[start:finish].replace(snippet, '')
        source = source[:start] + snippet + '\n' + body.lstrip('\r\n') + source[finish:]
    elif snippet.strip() not in source[start:finish]:
        source = source[:finish] + snippet + '\n  ' + source[finish:]
    return source

def sync(root=ROOT):
    main = root / 'Core/Src/main.c'
    source = main.read_text(encoding='utf-8')
    source = add_to_user_section(source, 'Includes', '\n#include "app.h"\n#include "lora_radio.h"')
    source = add_to_user_section(source, '2', '\n  App_Init();')
    # CubeMX's section 3 contains the loop's closing brace: insert BEFORE it.
    source = add_to_user_section(source, '3', '\n    App_Process();\n    HAL_Delay(1);', at_start=True)
    source = add_to_user_section(source, '4', '''
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
  if (GPIO_Pin == LORA_DIO1_Pin)
  {
    Radio_NotifyIrq();
  }
}
''')
    main.write_text(source, encoding='utf-8')
    project = root / 'MDK-ARM/stm32_send.uvprojx'
    tree = ET.parse(project)
    for target in tree.findall('./Targets/Target'):
        groups = target.find('Groups')
        for name, paths in {
            'Application/User/Telemetry': [f'../Core/Src/{name}.c' for name in
                ('app','ack_session','telemetry_protocol','dht11','timebase','oled','lora_radio','sx126x_hal_stm32')],
            'Drivers/SX126x': ['../Drivers/SX126x/sx126x.c'],
        }.items():
            for old in list(groups):
                if old.findtext('GroupName') == name:
                    groups.remove(old)
            group = ET.SubElement(groups, 'Group')
            ET.SubElement(group, 'GroupName').text = name
            files = ET.SubElement(group, 'Files')
            for path in paths:
                file = ET.SubElement(files, 'File')
                ET.SubElement(file, 'FileName').text = Path(path).name
                ET.SubElement(file, 'FileType').text = '1'
                ET.SubElement(file, 'FilePath').text = path
        include = target.find('./TargetOption/TargetArmAds/Cads/VariousControls/IncludePath')
        if include is None:
            raise RuntimeError('Cannot find Keil C include path; project schema changed')
        paths = (include.text or '').split(';')
        if '../Drivers/SX126x' not in paths:
            paths.append('../Drivers/SX126x')
        include.text = ';'.join(paths)
    ET.indent(tree, space='  ')
    tree.write(project, encoding='utf-8', xml_declaration=True)
    print('Application hooks and Keil source groups synchronized.')

if __name__ == '__main__':
    sync()
