# Instalar a DR2 no 86Box

Feito com `tools/vm-start.sh vm/cf27 /tmp/cf27.sock` e `tools/vm.py`.

1. BIOS: F1 (primeira vez) e o disquete de instalação inicia sozinho.
2. Idioma: 1. Preparar instalação: 1.
3. Trocar para o disquete de drivers (`fdd load 0 CAMINHO`) e Return.
4. Lista de drivers: 7, 7 e então 4, "Intel PIIX PCI EIDE/ATAPI" (Dev:7 Func:1).
5. Sem drivers adicionais: 1.
6. No programa de instalação: 1 (pronto), 1 (IDE Disk 0), 1 (disco inteiro), 1 (iniciar).
7. Retirar o disquete (`fdd eject 0`) e Return. O sistema reinicia pelo disco, em 640x480 cinza.
8. Configure: ícone do monitor, "#9 Motion 771 PCI (4MB Modes)", Add; Select, 800x600 60 Hz RGB:555/16, OK; Done; Save.
9. Instalar todos os pacotes (384 MB) e Restart.

Resultado: o assistente inicial abre em 800x600 com milhares de cores.

![Assistente inicial em cores](img/dr2-800x600-cor.png)
