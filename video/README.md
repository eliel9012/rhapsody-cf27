# Vídeo na DR2

`VBEDisplayDriver` mostra o Rhapsody em 800x600 com cores (555, ou 888 com
`RGB:888/32` no `Display Mode`). Ele pede o modo à BIOS da própria placa (VBE
2.0), executada por um pequeno interpretador de 16 bits dentro do kernel. Foi
feito para a NeoMagic 256AV do CF-27, e serve a outras placas com VBE 2.0.
Código próprio; os registradores da NeoMagic seguem o driver do XFree86 (MIT).

## Instalar

No Rhapsody, como root, dentro desta pasta:

```sh
gnumake && sh install.sh
```

Reinicie. Se o driver não achar um modo que sirva, o sistema usa VGA.

## Se a tela falhar

- No `boot:`, `config=Default` inicia com o VGA comum.
- Para remover: no `boot:`, digite `-s` e depois:

```sh
/sbin/fsck -y
/sbin/mount -w /
sh /usr/local/src/video/install.sh remove
sync; exit
```

## Testado no 86Box, em 22/12/2026

| Placa | Resultado |
|---|---|
| Matrox Mystique e Millennium, Cirrus GD5480 | 800x600 com cores |
| S3 Vision968 e ViRGE/DX (VBE 1.2), Voodoo3 (só 565) | recusadas, segue em VGA |

O interpretador foi comparado com um processador real em 7,4 milhões de casos,
sem diferença. `sh test/run.sh` repete isso no computador moderno.

## Falta

**Nada disto rodou no CF-27.** O 86Box não emula a NeoMagic: a detecção, o
tamanho do painel e a troca de 565 para 555 só passaram em testes simulados. A
BIOS do notebook pode ainda chamar a BIOS do sistema, caso que nenhuma placa
emulada exercitou. Não há cursor por hardware, aceleração nem volta de
suspensão.
