import importlib.util
from pathlib import Path
import shutil
import tempfile
import unittest
import xml.etree.ElementTree as ET

ROOT=Path(__file__).resolve().parent.parent
spec=importlib.util.spec_from_file_location('sync_project',ROOT/'scripts/sync_project.py')
module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)

class SyncTests(unittest.TestCase):
    def test_hooks_stay_inside_loop_and_sync_is_idempotent(self):
        with tempfile.TemporaryDirectory(dir=ROOT/"tests/build") as folder:
            root=Path(folder)
            for name in ('Core/Src/main.c','MDK-ARM/stm32_send.uvprojx'):
                p=root/name;p.parent.mkdir(parents=True,exist_ok=True);shutil.copyfile(ROOT/name,p)
            module.sync(root)
            source=(root/'Core/Src/main.c').read_text()
            begin=source.index('/* USER CODE BEGIN 3 */')
            close=source.index('}',begin)
            self.assertLess(source.index('App_Process();',begin),close)
            self.assertEqual(source.count('App_Init();'),1)
            self.assertEqual(source.count('void HAL_GPIO_EXTI_Callback'),1)
            before=[(root/n).read_bytes() for n in ('Core/Src/main.c','MDK-ARM/stm32_send.uvprojx')]
            module.sync(root)
            self.assertEqual(before,[(root/n).read_bytes() for n in ('Core/Src/main.c','MDK-ARM/stm32_send.uvprojx')])
            paths=[p.text for p in ET.parse(root/'MDK-ARM/stm32_send.uvprojx').findall('.//FilePath')]
            self.assertEqual(len(paths),len(set(paths)))

if __name__=='__main__':unittest.main()

