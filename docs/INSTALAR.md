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

Para instalar sem trocar o disco, junto com o Windows, veja
[AO-LADO-DO-WINDOWS](AO-LADO-DO-WINDOWS.md).

## Pôr todos os drivers e programas

1. No Mac, junte tudo num arquivo só. O script baixa e confere os códigos de fora:

```sh
tools/pacote.sh /tmp/rhapsody
```

2. Leve `/tmp/rhapsody/pacote.tar` para a DR2. [REDE.md](REDE.md) mostra como ligar a rede do emulador.
3. Na DR2, como root, com o relógio certo:

```sh
mkdir -p /usr/local/src
cd /usr/local/src
tar xf /caminho/pacote.tar
sh guest/instalar-tudo.sh cf27
```

4. Reinicie. Cada usuário roda uma vez `/usr/local/bin/rhrand-init`, para HTTPS e SSH.

Para instalar só os drivers, copie apenas as pastas `guest net ppp usb video sound`.

O cartão de rede não divide a interrupção. Se o som ou outro dispositivo sumir, veja no
`dmesg` se os dois querem a mesma IRQ e escolha outra para o cartão:

```sh
IRQ=10 sh guest/rede.sh EtherLink3 EtherLink3PCMCIA dhcp cf27
```

Testado em 22/12/2026, a partir de um sistema limpo no 86Box: um tom de 10 s sem falhas
enquanto 19 MB chegavam pela rede e o pendrive era lido, com os dados conferidos.
