# TLS 1.2 e `hget`

Cliente TLS para a DR2 sobre o [BearSSL](https://bearssl.org) 0.6 (MIT, C puro),
base para o navegador.

| Arquivo | O que é |
| --- | --- |
| `rhtls.h`, `rhtls.c` | biblioteca: conexão TLS bloqueante, com tempo limite |
| `rhrand.h`, `rhrand.c`, `rhrand-init.c` | números aleatórios (a DR2 não tem `/dev/random`) |
| `hget.c` | busca uma URL http ou https |
| `compat/stdint.h` | o cabeçalho que falta na DR2 |
| `build-bearssl.sh`, `test-bearssl.sh`, `Makefile` | compilação e testes, dentro do Rhapsody |
| `fetch.sh` | baixa e confere o BearSSL e os certificados raiz, no Mac |

## Instalar

No Mac: `tls/fetch.sh /tmp/tls-src`. Leve para o Rhapsody a pasta `tls`, o
BearSSL descompactado (em `/usr/local/src/bearssl-0.6`) e o `cacert.pem`
(veja [DESENVOLVER](https://github.com/eliel9012/rhapsody-cf27/blob/main/docs/DESENVOLVER.md)). No Rhapsody, como root:

    date -u 202612222100            # o relógio costuma dizer 1998
    cd /usr/local/src/tls
    make                            # compila o BearSSL na primeira vez (uns 10 min no 86Box)
    make install CA=/caminho/cacert.pem
    rhrand-init                     # uma vez por usuário

**Relógio:** com a data errada nenhum certificado vale. O `rhtls` recusa
conectar se o relógio estiver antes de meados de 2025. `date -u AAAAMMDDhhmm`
acerta a hora UTC.

**Certificados raiz:** os da Mozilla, de <https://curl.se/ca/cacert.pem>
(MPL 2.0), em `/usr/local/etc/ssl/cacert.pem`, ou em `$RHTLS_CA`. Atualize de
tempos em tempos.

## Usar

    hget [-v] [-i] [-C cafile] [-t segundos] URL [arquivo]

Segue até 10 redirecionamentos (avisa se cair de https para http), entende
`chunked`, grava em `arquivo.part` e só renomeia se a transferência terminar
inteira. Termina com 0, 1 (falha) ou 8 (o servidor respondeu 400 ou mais). Não
fala com proxy, não comprime e não aceita usuário na URL.

A biblioteca está descrita em `rhtls.h`. Ligue com `-lrhtls -lbearssl`. Ela
guarda as últimas 8 sessões e as retoma, o que evita refazer o handshake.

## O que é verificado

Cadeia até uma raiz do pacote, validade, nome do servidor, chaves RSA de 2048
bits ou mais, sem MD5 nem SHA-1 nas assinaturas. Só TLS 1.2, com ECDHE; sem
RC4, 3DES, RSA estático nem DHE.

Limites:

- **não há consulta de revogação**: um certificado revogado é aceito;
- não há HSTS, fixação de chaves nem Certificate Transparency;
- https para um endereço IP não funciona;
- o BearSSL não recebe mais versões com frequência (0.6 é de 2018).

## TLS 1.3

Não há. O BearSSL vai só até o 1.2, que quase todos os sites ainda aceitam; um
site que exija 1.3 não abre. Alternativas vistas, **nenhuma testada aqui**:
Mbed TLS 3 e picotls pedem C99 (o picotls precisa ainda de outra biblioteca
para os certificados); o wolfSSL é GPL ou pago; o OpenSSL 3 (Apache 2.0) se diz
ANSI C, mas é muito grande e é o candidato a tentar se o 1.3 fizer falta.

## O compilador

O GCC 2.7.2.1 **gera código errado** no BearSSL com `-O2
-fomit-frame-pointer`: MD5 errado, erro de barramento e erro interno em
`ec_c25519_m31.c`. Tudo é compilado com `-O`, e assim passam `test_crypto all` e
`test_x509` do próprio BearSSL (`sh test-bearssl.sh FONTE`, na pasta da
`libbearssl.a`; leva mais de meia hora no 86Box). Repita esse teste se mudar de
opções.

## Números aleatórios

Um arquivo de semente secreto (`~/.rhrand.seed`, ou `$RHRAND_SEED`, modo 0600)
é misturado a dados frescos (contador de ciclos, hora, processo, memória) num
HMAC-DRBG com SHA-256. O arquivo é trocado antes de sair o primeiro byte. Sem
semente válida, nada conecta: não existe plano B fraco.

Três maneiras de criar a semente, da melhor para a pior:

1. `rhrand-init -f ARQUIVO`: 32 bytes ou mais de outra máquina
   (`head -c 64 /dev/urandom > semente` no Mac). Leve o arquivo por um caminho
   em que você confie e apague-o depois;
2. `rhrand-init`: digite até o contador zerar (160 teclas, contando no máximo
   um bit cada);
3. `rhrand-init -j`: sozinho, pelo tremor dos tempos. **É o mais fraco**: num
   emulador o relógio é simulado, e o teste só vê se os tempos variam, não se
   são imprevisíveis. Não use para chaves que importem.

Limites:

- quem lê a semente (root, ou quem pega o disco ou a imagem da máquina) pode
  calcular o que sairá depois;
- **ao clonar uma máquina virtual ou voltar um instantâneo, crie outra
  semente**: os dados frescos podem não bastar para separar as cópias;
- os dados frescos não são contados como segredo;
- não foi auditado por terceiros.

## Medidas

86Box, Pentium II 300, num Mac M3 Max; no notebook os números serão outros.

| Operação | Velocidade |
| --- | --- |
| SHA-256 | 6,8 MB/s |
| ChaCha20-Poly1305 | 7,4 MB/s |
| AES-128-GCM | 0,9 MB/s |
| RSA-2048, verificar | 45 /s |
| X25519 | 79 /s |
| ECDSA P-256 / P-384, verificar | 14 /s / 4,4 /s |

Com `hget`: carregar os certificados raiz leva de 1 a 2 s por execução; a
conexão (DNS, TCP e TLS) levou de 0,9 a 5 s; uma sessão retomada, 0,1 s.
