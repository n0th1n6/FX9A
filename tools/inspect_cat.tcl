# Read-only STM32F103 CAT snapshot. Does not halt, reset, program, or read DR.
# Example: openocd -f interface/stlink.cfg -f target/stm32f1x.cfg -f tools/inspect_cat.tcl
# SR is read without DR so this script does not consume received bytes.
gdb_port disabled
tcl_port disabled
telnet_port disabled
init
echo "RCC_CR_CFGR [read_memory 0x40021000 32 3]"
echo "RCC_APB_ENABLE [read_memory 0x40021018 32 2]"
echo "AFIO_MAPR [read_memory 0x40010004 32 1]"
echo "GPIOA_CRH_IDR_ODR [read_memory 0x40010804 32 3]"
echo "USART1_SR [read_memory 0x40013800 32 1]"
echo "USART1_BRR_CR1_CR2_CR3 [read_memory 0x40013808 32 4]"
echo "DMA1_ISR [read_memory 0x40020000 32 1]"
echo "DMA1_CH4 [read_memory 0x40020044 32 4]"
shutdown
