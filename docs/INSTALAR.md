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

## Pôr todos os drivers

1. No computador moderno, baixe o microcódigo do som: `sh sound/fetch-microcode.sh`.
2. Copie as pastas `guest net ppp usb video sound` para `/usr/local/src` da DR2.
   [REDE.md](REDE.md) mostra como ligar a rede do emulador; `tools/leva.sh` copia uma pasta por ela.
3. Na DR2, como root:

```sh
cd /usr/local/src
sh guest/instalar-tudo.sh cf27
```

4. Reinicie.

O cartão de rede não divide a interrupção. Se o som ou outro dispositivo sumir, veja no
`dmesg` se os dois querem a mesma IRQ e escolha outra para o cartão:

```sh
IRQ=10 sh guest/rede.sh EtherLink3 EtherLink3PCMCIA dhcp cf27
```

Testado em 22/12/2026, a partir de um sistema limpo no 86Box: um tom de 10 s sem falhas
enquanto 19 MB chegavam pela rede e o pendrive era lido, com os dados conferidos.
