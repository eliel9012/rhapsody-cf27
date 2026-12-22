# O que há no CD da DR2 (Intel)

Lido diretamente da imagem com `tools/ufs.py`.

- O CD não é ISO 9660: tem rótulo NeXT (`dlV3`) e um UFS little-endian em 0xa0000.
- Partida por dois disquetes: instalação e drivers.
- Compilador GCC 2.7.2.1 (C, C++ e Objective-C), com alvos i386 e PowerPC; `gdb`, `gnumake`, `kl_ld`, `driverLoader`.
- 58 cabeçalhos do DriverKit em `System.framework/Versions/B/Headers/driverkit`. Nenhum exemplo de driver encontrado.
- O driver `VGA` declara `640x480, ColorSpace: BW:2`. É por isso que, sem driver para a placa, a tela fica em tons de cinza.
- Existe driver do IBM ThinkPad 560/760ED em 800x600, 15 bits: bom modelo para um painel de notebook.
- `PCIC` (Intel 82365) e `PCMCIABus` presentes; sem CardBus, sem USB, sem NeoMagic, sem NE2000.
- Som: Beep, ES1x88, Microsoft Sound System, Sound Blaster 8 e 16.
- Rede: DEC 21040/21140/21142, Intel 8255x, 3Com EtherLink III e XL, SMC.
- Manual: 32 MB de RAM no mínimo, disco de 750 MB, mouse serial ou PS/2.
