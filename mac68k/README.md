# Mac68k: programas do Mac clássico no Rhapsody

O Rhapsody para PC saiu sem a Blue Box, a parte que abria programas do Mac OS.
Esta pasta traz de volta uma parte dela: o **Basilisk II**, um Macintosh com
processador 68040, portado para o Rhapsody DR2 x86. Ele roda numa janela do
Workspace e abre o Mac OS 8.1 e os programas feitos para os Macs 68k.

Programas só para PowerPC não abrem.

![Netscape 3.01 no Mac OS 8.1](../docs/img/mac68k-netscape.png)

Testado no 86Box, com um Pentium II emulado: instalação do Mac OS 8.1 pelo CD,
ClarisWorks 1, Netscape 3.01 numa página de hoje, sons de alerta, voz
sintetizada e telas de 1, 8, 16 e 32 bits. **Ainda não foi testado no CF-27.**

## O que você precisa ter

Nada disso está aqui, porque pertence à Apple:

- a ROM de um Mac 68k de 1 MB (testada: Quadra 650);
- o CD do Mac OS 8.1, a última versão para 68k, em arquivo de imagem.

O System 7.0 não abre com a ROM do Quadra 650; ele precisa do 7.1 ou mais novo.

## Montar o programa

Na DR2, com o Developer instalado:

1. Pegue o [macemu](https://github.com/cebix/macemu) na versão `00ef1ff`
   (janeiro de 2002, próxima do compilador da DR2).
2. Copie para `BasiliskII/src/slirp` a pasta de mesmo nome da versão `41fd8d2`.
3. Aplique os arquivos de `patches/` dentro de `BasiliskII`.
4. Rode `sh build.sh /caminho/BasiliskII/src /caminho/saida install`.

O `Mac68k.app` vai para `/Local/Applications`.

## Preparar o Mac

Crie a pasta `Mac68k` na sua pasta pessoal e ponha nela a ROM (com o nome
`ROM`) e a imagem do CD. Crie um disco vazio de 200 MB:

    perl -e 'open(F,">MacHD.img"); seek(F,209715199,0); print F chr(0)'

As escolhas ficam em `~/.basilisk_ii_prefs`:

    rom ROM
    disk MacHD.img
    cdrom MacOS8_1.iso
    bootdriver -62
    ramsize 33554432
    modelid 14
    cpu 4
    fpu true
    screen win/640/480/8

Abra o Mac68k com dois cliques. Ele parte pelo CD, oferece formatar o disco
vazio e o instalador faz o resto. Depois, apague a linha `bootdriver` para
partir pelo disco.

- `disk` pode aparecer várias vezes; imagens de disquete também servem ali.
- `screen win/largura/altura/bits` aceita 512x384, 640x480 e 800x600, de 1 a
  32 bits. Com 8 bits é mais rápido.
- `nosound true` desliga o som, `ether none` desliga a rede e
  `idlewait false` tira o descanso do Mac parado. Com ele, o Mac ocioso gasta
  cerca de 11% do processador; sem ele, quase tudo.
- O que der errado fica escrito em `~/Mac68k/log`.

## Internet

O Mac enxerga uma placa Ethernet. No painel **TCP/IP** escolha *Ethernet* e
*Using DHCP Server*. As conexões saem pelo Rhapsody, então servem tanto pela
placa de rede quanto pela linha discada, e não é preciso ser root.

Sites só com HTTPS não abrem nos navegadores daquela época.

## O que falta

- Gravar som: o SimpleSound abre, toca e mostra a janela de gravação, mas nada é
  gravado (o driver de som só toca).
- Se outro programa do Rhapsody ocupar o processador inteiro, a fala do Mac corta:
  não sobra tempo para gerar o som.
- Imagens na opção `floppy` não montam; use `disk`.

## Testes

`test/cputest.sh` compara 79 instruções do 68k com uma referência feita em
outro computador, confere a soma da ROM calculada pelo próprio 68k emulado e
mede a velocidade.

## Licença

Basilisk II é de Christian Bauer e outros, sob a GPL versão 2 ou mais nova, e o
slirp é de Danny Gasparovski. O código desta pasta segue a mesma GPL.
