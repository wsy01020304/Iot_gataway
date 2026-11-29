"""Read gateway Modbus RTU snapshot (requires pyserial only for live access)."""
import argparse
import struct

def crc16(data):
    crc=0xffff
    for b in data:
        crc^=b
        for _ in range(8):crc=(crc>>1)^0xa001 if crc&1 else crc>>1
    return crc

def request(address=1,start=0,count=32):
    data=struct.pack('>BBHH',address,3,start,count)
    return data+struct.pack('<H',crc16(data))

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port');parser.add_argument('--frame',action='store_true',help='print request without opening hardware')
    parser.add_argument('--count',type=int,choices=[32,64],default=32,help='64 also reads wear and task diagnostics')
    args=parser.parse_args();frame=request(count=args.count)
    if args.frame:print(frame.hex(' ').upper());return
    if not args.port:parser.error('--port COM5 is required unless --frame is used')
    import serial
    with serial.Serial(args.port,115200,timeout=1,parity='N',stopbits=1) as ser:
        ser.reset_input_buffer();ser.write(frame);ser.flush();head=ser.read(3)
        if len(head)!=3:raise RuntimeError('No Modbus reply: check port, A/B, P5 and power')
        size=2 if head[1]&0x80 else head[2]+2
        data=head+ser.read(size)
        if len(data)!=3+size or crc16(data[:-2])!=int.from_bytes(data[-2:],'little'):raise RuntimeError('Short reply / bad CRC')
        if head[1]&0x80:raise RuntimeError(f'Modbus exception {head[2]}')
        if head[2]!=args.count*2:raise RuntimeError('Unexpected register count')
        regs=struct.unpack(f'>{args.count}H',data[3:-2])
        for address,value in enumerate(regs):print(f'{address:02d}: {value:5d} (0x{value:04X})')
        temp=regs[5] if regs[5]<32768 else regs[5]-65536
        print(f'Node {regs[4]}: {temp/10:.1f} C, {regs[6]/10:.1f} %RH')

if __name__=='__main__':main()
