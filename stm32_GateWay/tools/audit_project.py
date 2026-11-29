"""Audit generated peripheral configuration and application waiting rules."""
from pathlib import Path
import re

ROOT=Path(__file__).resolve().parents[1]
def read(p):return (ROOT/p).read_text(encoding='utf-8')
def require(ok,message):
    if not ok:raise SystemExit('AUDIT FAILED: '+message)

ioc=dict(line.split('=',1) for line in read('gateway.ioc').splitlines() if '=' in line)
channels={'SPI3_RX':('0','DMA2_Channel1'),'SPI3_TX':('1','DMA2_Channel2'),'USART3_RX':('2','DMA1_Channel3'),'USART3_TX':('3','DMA1_Channel2')}
instances=[]
for request,(index,channel) in channels.items():
    require(ioc[f'Dma.{request}.{index}.Instance']==channel,f'{request} DMA mapping')
    instances.append(channel)
require(len(set(instances))==4,'DMA collision')
require(ioc['Dma.USART3_RX.2.Mode']=='DMA_CIRCULAR','ESP RX must be circular DMA')
for pin,signal in [('PB3','SPI3_SCK'),('PB4','SPI3_MISO'),('PB5','SPI3_MOSI'),('PB10','USART3_TX'),('PB11','USART3_RX')]:
    require(ioc[pin+'.Signal']==signal,'pin mapping '+pin)
require(ioc['NVIC.TimeBase']=='TIM6_IRQn','HAL timebase selection')
require('HAL_NVIC_EnableIRQ(TIM6_IRQn)' in read('Core/Src/stm32f1xx_hal_timebase_tim.c'),'TIM6 interrupt must be enabled')
require(not re.search(r'void\s+SysTick_Handler\s*\(',read('Core/Src/stm32f1xx_it.c')),'duplicate FreeRTOS SysTick handler')
require('HAL_TIM_MODULE_ENABLED' in read('Core/Inc/stm32f1xx_hal_conf.h'),'HAL timer module')
require('HAL_TIM_IRQHandler(&htim6)' in read('Core/Src/stm32f1xx_it.c'),'HAL tick dispatch')
for p in (ROOT/'App/Src').glob('*.c'):
    source=p.read_text(encoding='utf-8')
    require(not re.search(r'\bHAL_Delay\s*\(',source),p.name+' contains HAL_Delay')
    require(not re.search(r'while\s*\(\s*[A-Za-z_]\w*\s*\)',source),p.name+' contains flag spin')
require('Gateway_Init();' in read('Core/Src/freertos.c'),'application task initialization hook')
rtos=read('Core/Inc/FreeRTOSConfig.h')
require('Gw_AssertAt(__FILE__, __LINE__)' in rtos and not re.search(r'for\s*\(\s*;\s*;\s*\)',rtos),'assert failure must record location and reset without a disabled-IRQ spin')
require(re.search(r'#define\s+configUSE_PREEMPTION\s+1\b',rtos),'preemption')
require(re.search(r'#define\s+configUSE_TIME_SLICING\s+1\b',rtos),'equal-priority time slicing')
require(re.search(r'#define\s+configCHECK_FOR_STACK_OVERFLOW\s+2\b',rtos),'stack overflow checking')
require(re.search(r'#define\s+configUSE_MALLOC_FAILED_HOOK\s+1\b',rtos),'allocation failure hook')
require(ioc['FREERTOS.configTOTAL_HEAP_SIZE']=='36864','36 KB RTOS heap configuration')
for path in ['Core/Src/dma.c','Core/Src/usart.c','Core/Src/spi.c','Core/Src/gpio.c']:
    for irq,priority in re.findall(r'HAL_NVIC_SetPriority\((\w+),\s*(\d+),',read(path)):
        require(int(priority)>=5,f'{irq} IRQ must be allowed to call FreeRTOS FromISR APIs')
print('Project audit passed: DMA, pins, TIM6/RTOS tick, application hooks, no HAL_Delay/flag spins')
