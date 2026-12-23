# Desenvolver para a DR2

O código é escrito no Mac e compilado dentro do Rhapsody, no 86Box.

## Uma máquina virtual por trabalho

```bash
tools/vm-clone.sh NOME                      # cria vm/NOME a partir de vm/cf27/hd-dev.img
tools/vm-start.sh vm/NOME /tmp/NOME.sock    # fica em primeiro plano; use em segundo plano
tools/vm.py -s /tmp/NOME.sock until:30:boot: k:ret w:45 shot:/caminho/tela.png
tools/sh.py -s /tmp/NOME.sock 'uname -a'    # shell de root pela serial
tools/sh.py -s /tmp/NOME.sock '(sleep 1; /sbin/shutdown -h now) >/dev/null 2>&1 &'
tools/vm.py -s /tmp/NOME.sock quit          # só depois de "safe to turn off"
```

`sh.py` só responde quando o login está pronto, uns 70 s depois de ligar. O
`/tmp` do Rhapsody é esvaziado a cada partida.

## Passar arquivos

Sirva uma pasta em `127.0.0.1:8127` (`python3 -m http.server 8127 --bind
127.0.0.1`). O Rhapsody a enxerga em `10.0.2.2`. `SOCK=/tmp/NOME.sock
tools/leva.sh PASTA RAIZ_WEB` copia a pasta para `/usr/local/src`.

## Módulos de kernel

O exemplo que funciona é [`ppp/kernel`](../ppp/kernel).

- Kernel 4.4BSD sobre Mach (`kernel-105.6`), GCC 2.7.2.1, só C89.
- Defines: `-static -fno-builtin -DKERNEL -D_KERNEL -DMACH_USER_API -DNeXT -Di386`.
  Sem `MACH_USER_API`, os cabeçalhos pedem arquivos que a Apple não distribuiu.
- O `cc` ignora `-include`, sem avisar. Inclua o cabeçalho no próprio arquivo e
  confira com `nm` se o objeto não saiu vazio.
- `kern/queue.h` não existe; use um atalho para `kernserv/queue.h`.
- `kl_ld` monta o `_reloc`; `kl_util -a ARQUIVO`, `kl_util -l NOME`, `kl_util -s
  NOME`, `kl_util -d NOME` instalam, carregam, mostram e removem.
- `sync` antes de carregar: um erro derruba o sistema.
- Símbolos do kernel: `nm /mach_kernel`. Código: `gdb -batch -x CMDS /mach_kernel`.
- Drivers DriverKit (`.config`) são ligados com `ld -bundle -undefined suppress`,
  como em `/System/Developer/Makefiles/pb_makefiles/driver.make`, ficam em
  `/private/Drivers/i386` e entram em `"Active Drivers"` de
  `System.config/Instance0.table`. `guest/rede.sh` mostra como.

## Regras

Nada da Apple nem de terceiros sem licença livre entra no repositório: nem
binários, nem ROMs, nem imagens. Código aproveitado mantém o aviso de copyright.

## Defeitos da DR2 já encontrados

- `siglongjmp()` derruba o programa (Bus error), mesmo num teste de 15 linhas.
  Use `setjmp()` e `longjmp()`, que também guardam a máscara de sinais.
- O `lookupd` lê o `resolv.conf` uma vez, não pode ser reiniciado e, se o
  servidor de nomes não responde, prende a partida em "Starting lookupd". Por
  isso o `resolv.conf` aponta para `127.0.0.1`, onde roda o
  [`dnsrelay`](../net/dnsrelay); os servidores de verdade ficam em
  `/etc/resolv.upstream`.
- **O `cc` gera código errado com `-O2 -fomit-frame-pointer`** (visto no
  BearSSL: MD5 errado, erro de barramento). Use `-O`.
- O preprocessador padrão da Apple não entende parte do código mais novo;
  `-traditional-cpp` resolve.
- O `make` é o GNU 3.74, sem pré-requisitos de ordem (`|`), e o `ar` corta
  nomes compridos.
- A página do Mach tem 8 KB. Uma faixa de memória com tamanho múltiplo só de
  4 KB derruba o kernel mais tarde (`pmap_remove_range`).
- O servidor de janelas mapeia a primeira faixa de memória do dispositivo de
  vídeo: o framebuffer tem de estar nela.
- No 86Box, `regs` e `memr ... linear` (endereço do kernel + `C0000000h`) dão a
  pilha de um pânico.
- A descrição de um dispositivo PCI chega ao driver sem a IRQ: leia o
  registrador `3Ch` e chame `setInterruptList` no `probe:`.
- Numa IRQ compartilhada, o DriverKit desliga a interrupção antes de chamar o
  tratador; chame `IOEnableInterrupt` em todos os caminhos.
- Um driver de som só aparece para o SoundKit com `SMAP audio0 audioMessages 0`
  e `ADVERTISE audio0` no `Load_Commands.sect`.
- O Workspace só abre com dois cliques um programa que traga o ícone num
  segmento `__ICON`; sem ele, nada acontece. Veja `browser/build.sh`.
- Uma janela com o conteúdo colado no fundo da tela esconde a barra de
  redimensionar, que fica abaixo do conteúdo. Deixe 10 pontos.
- Nunca rode duas compilações da mesma pasta ao mesmo tempo. Dois `strip` no
  mesmo arquivo derrubam o kernel: em `ufs_rename`, o nome de origem some entre
  as duas buscas e `ufs_remove` recebe um vnode nulo ("Kernel Trap", tipo 0Dh).
- O 86Box ignora o `kill` comum. Desligue o Rhapsody por dentro
  (`shutdown -h now`), use `kill -9` e confira com `pgrep`: dois emuladores no
  mesmo disco o estragam, e o que fecha depois regrava o `86box.cfg`.
- Não existe `/dev/zero`. Para criar um arquivo grande e vazio, use o `seek` do
  `perl` (exemplo em [`mac68k`](../mac68k/README.md)).
- Não há `-lm` (a matemática está no System framework), STL, `inet_ntop` nem
  `getaddrinfo`. O g++ é o 2.7.2 e o C não aceita declarações no meio do bloco.
- Uma `NSView` posta como `contentView` fica alguns pontos fora do lugar; ponha-a
  dentro do `contentView` que a janela já tem.
- Num programa aberto pelo Workspace, a saída de erro é o console. Para guardar
  mensagens, redirecione para um arquivo.
- Para tocar som sem parar, use `snddriver_stream_*` com pedaços de 16 KB e dois
  na fila (cerca de 190 ms de atraso). `NXPlayStream` não funciona na DR2 para
  PC, porque ninguém responde a ele, e `SNDStartPlaying` deixa de 1 a 5 ms de
  silêncio entre um pedaço e outro. Complete cada pedaço antes de mandar: a sobra
  em branco vira falha no som. O Mac68k começa com três na fila e vai até cinco
  se eles chegarem tarde. Exemplo em `mac68k/src/rh_sound.m`.
- Não use `select()` como espera em duas linhas de execução. O Mac68k travou
  com as duas dormindo nele para sempre. A causa não foi achada; uma mensagem do
  Mach com prazo (`msg_receive` e `RCV_TIMEOUT`) resolveu.
- Ao levar uma pasta de uma máquina para outra, apague os `.o`. Com os relógios
  diferentes, o programa parece em dia e o código novo não entra.
