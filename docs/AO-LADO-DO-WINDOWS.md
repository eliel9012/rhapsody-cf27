# Instalar ao lado do Windows 98 e do XP

O disco do CF-27 não vai ser trocado. O Rhapsody entra em mais uma partição, e
o menu de partida do Windows XP passa a mostrar as três opções.

**Ensaiado no 86Box em 23/12/2026** com um disco de quatro partições: três
alheias, com conteúdo conhecido, e o Rhapsody na última. Ele partiu até a tela de
entrada, e os trechos conferidos das outras três ficaram iguais. O ensaio imita o
que o NTLDR faz; este caminho, pelo `BOOT.INI`, não foi testado no notebook.

**No CF-27, em 26/12/2026, usamos outro caminho:** o GRUB4DOS, que o notebook já
tinha, chama o setor de partida da partição do Rhapsody (`rootnoverify (hd0,2)`,
`chainloader +1`, `boot`). O XP e o 98 continuam no mesmo menu. A partição fica
depois dos 8,4 GB, com um carregador ajustado que ainda não está aqui.

## Como funciona

- O `boot1` do Rhapsody ignora de onde foi chamado: lê a tabela do primeiro
  disco e procura uma partição primária do tipo **A7**.
- Por isso basta guardar uma cópia dele (512 bytes) num arquivo e pôr uma linha
  no `BOOT.INI`. O setor de partida do disco e a partição ativa não mudam.
- O carregador lê o disco pela BIOS antiga: a partição precisa **terminar antes
  de 8,4 GB** (setor 16.450.560).
- A etiqueta de disco do Rhapsody guarda posições contadas do início do disco.
  `tools/partida/disco-dividido.py particao` ajusta a imagem para o lugar onde
  ela vai ficar. Copiar a imagem sem isso não funciona.

## O que falta saber do notebook

1. O tamanho do disco e, de cada partição, o início, o tamanho e o tipo
   (primária ou lógica). No XP: Iniciar, Executar, `diskmgmt.msc`; e
   `msinfo32`, em Componentes, Armazenamento, Discos, que mostra o deslocamento
   inicial de cada uma.
2. Quanto espaço livre tem a partição de dados.
3. O conteúdo do `C:\BOOT.INI`.
4. Se há leitor de CD ou de disquete.

O disco aceita quatro partições primárias, ou três e uma estendida. Com três
primárias cabe mais uma.

## Passos

1. **Cópia de segurança do disco inteiro** em outro computador, e um teste de
   que ela pode ser lida. Sem isso, não seguir.
2. Encolher a partição de dados para abrir 2 GB dentro dos primeiros 8,4 GB. O
   XP não encolhe partições; isso pede uma ferramenta própria, como o GParted
   em CD. É o passo mais arriscado.
3. Criar ali uma partição primária do tipo A7, começando num setor par.
4. No Mac, preparar a imagem para esse setor:

```sh
python3 tools/partida/disco-dividido.py particao DISCO.img SETOR rhapsody-particao.img
```

5. Gravar a imagem **nessa partição**, conferindo antes número, início e tamanho.
6. Copiar `RHAP.BIN` para `C:\` e acrescentar ao `BOOT.INI`, em
   `[operating systems]`:

```ini
C:\RHAP.BIN="Rhapsody DR2"
```

7. Testar primeiro o XP e o 98, depois o Rhapsody.

Para desfazer, basta apagar a linha do `BOOT.INI`; a partição pode ficar ou ser
removida depois.

## Repetir o ensaio

```sh
python3 tools/partida/disco-dividido.py cria DISCO.img vm/dividido/hd.img
python3 tools/partida/disco-dividido.py confere vm/dividido/hd.img
```
