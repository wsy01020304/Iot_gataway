"""Verify Intel HEX checksums, image range and Cortex-M3 vector table."""
from pathlib import Path
import hashlib

path=Path(__file__).resolve().parents[1]/'output/firmware/gateway.hex'
image={};upper=0;eof=False
for line in path.read_text().splitlines():
    assert line.startswith(':'),'Intel HEX record prefix'
    data=bytes.fromhex(line[1:]);assert len(data)==data[0]+5,'record length'
    assert sum(data)%256==0,'record checksum'
    length,address,kind=data[0],int.from_bytes(data[1:3],'big'),data[3]
    if kind==4:upper=int.from_bytes(data[4:6],'big')<<16
    elif kind==0:
        for index,value in enumerate(data[4:4+length]):
            target=upper+address+index
            assert 0x08000000<=target<0x08080000,'outside STM32F103ZE flash'
            image[target]=value
    elif kind==1:eof=True
assert eof and len(image)>10000,'empty or incomplete image'
vectors=bytes(image[0x08000000+i] for i in range(8))
stack,reset=int.from_bytes(vectors[:4],'little'),int.from_bytes(vectors[4:],'little')
assert 0x20000000<stack<=0x20010000 and stack%8==0,'invalid initial stack'
assert reset&1 and 0x08000000<=reset<0x08080000,'invalid reset vector'
digest=hashlib.sha256(path.read_bytes()).hexdigest()
path.with_suffix('.sha256').write_text(digest+'  gateway.hex\n')
print(f'HEX verified: {len(image)} bytes, MSP=0x{stack:08X}, Reset=0x{reset:08X}')
