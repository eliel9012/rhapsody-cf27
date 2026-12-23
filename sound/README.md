# Som no Rhapsody DR2: Yamaha YMF744 (família DS-1)

Driver DriverKit (`YMFAudio`, subclasse de IOAudio) para o chip do CF-27:
YMF744B, PCI 1073:0010, codec AC'97. Usa o modo nativo DS-1 (DSP com
microcódigo), não o modo Sound Blaster.

Faz: reprodução linear de 16 bits, mono e estéreo, 4000 a 48000 Hz, volume e
mudo, com IRQ compartilhada. Não faz: gravação, S/PDIF, MIDI/FM,
suspender/retomar.

A tabela também lista os IDs de YMF724/724F/740/740C/754. Só o 744 foi testado.

## Instalação

1. Em uma máquina com TLS atual (o DR2 não serve), dentro desta pasta:
   `sh fetch-microcode.sh`
2. Copie a pasta para o DR2 (precisa do `cc` e dos headers de desenvolvimento).
3. No DR2, como root, dentro da pasta: `sh install.sh` e reinicie.

Para remover: `sh install.sh remove` e reinicie. A tabela original do sistema
fica em `System.config/Instance0.table.pre-sound`.

`"Verbose" = "Yes"` na `Instance0.table` do driver registra cada início e
parada, com contadores de interrupção, no `dmesg`.

## Testado (86Box, YMF744 emulado, nunca em hardware real)

Medido gravando a saída do emulador, com o programa SoundKit `test/tone.c`:

| Teste | Resultado |
|---|---|
| 8000, 11025, 16000, 22050, 32000, 44100, 48000 Hz, estéreo 440/660 e mono 1000 | frequência com erro menor que 0,1 Hz, duração exata, canais separados |
| volume por canal e mudo | atenuação segue o ajuste; mudo em silêncio |
| `.snd` mu-law e linear 8 bits (8012 Hz) | frequência e duração corretas |
| sons do sistema (Ping, Sosumi, Frog) | durações corretas; Frog comparado amostra a amostra (correlação 0,9975) |
| bip do sistema no Workspace | tocou (800 Hz, 77 ms) |
| cinco sons seguidos; dois programas juntos; processo morto no meio | corretos |
| IRQ 9 dividida com placa de rede Intel 82557, 12 MB de download tocando | 10,000 s sem falha, todos os downloads completos |
| boot, desligamento, desligamento durante reprodução | normais |

O teste de IRQ compartilhada exigiu mudar o roteamento PCI no prompt `boot:`
pela automação do emulador; o emulador, sozinho, deu IRQ 10 ao chip.

Para repetir: aplique `86box-ymf7xx-record.patch` em uma **cópia** do código do
86Box e compile (sem isso o comando `audio` da automação não grava o DS-XG).
Use `sndcard = ymf744`, grave com `audio start <pasta>`, rode `test/run.sh` no
DR2 e analise com `python3 -I test/analyze.py main.wav`.

## Só o notebook real pode dizer

- Se o microcódigo funciona no DSP: o 86Box não o executa, apenas imita o
  comportamento. A leitura de volta da carga conferiu, nada além disso.
- Se o codec e o amplificador do CF-27 produzem som com estes ajustes
  (mixer, EAPD, GPIO, volume de hardware).
- IRQ 9 junto com os outros dispositivos reais, BAR e IRQ dados pela BIOS.
- Qualidade de som, ruídos, tempos de reset do codec, energia.

## Fontes e licenças

- `ymf.c`, `ymf.h`: registradores, inicialização e filtros baseados no driver
  `yds` do OpenBSD, copyright (c) 2000, 2001 Kazuki Sakamoto e Minoura Makoto,
  licença BSD (mantida nos arquivos).
- Microcódigo (`microcode/yds_hwmcode.h`): **não está no repositório**.
  Copyright (c) 1997-1999 Yamaha Corporation. O cabeçalho do OpenBSD cita uma
  mensagem particular da Yamaha: "Free distribution, No restriction for their
  distribution, We do not make any support." Não há texto de licença formal
  (o `alsa-firmware` traz o arquivo sem termos próprios), por isso o script o
  baixa da origem e confere o SHA-256. O driver compilado contém o
  microcódigo: não distribua o binário sem decidir essa questão.
