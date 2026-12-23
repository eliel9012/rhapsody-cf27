# Cliente SSH

`dbclient` e `dropbearkey` do [Dropbear](https://matt.ucc.asn.au/dropbear/dropbear.html)
2026.95 (licença no `LICENSE` do próprio código), com um pequeno conjunto de
correções. O código do Dropbear não fica no repositório.

| Arquivo | O que é |
| --- | --- |
| `fetch.sh` | baixa o Dropbear e confere o SHA-256, no Mac |
| `build.sh` | aplica as correções, configura e compila, no Rhapsody |
| `patches/` | as correções |
| `localoptions.h` | algoritmos escolhidos |
| `compat/stdbool.h` | o cabeçalho que falta na DR2 |

## Instalar

Primeiro instale o que está em [`tls`](../tls) (o SSH usa o mesmo gerador de
números aleatórios). No Mac: `ssh/fetch.sh /tmp/ssh-src`, descompacte e leve
para o Rhapsody a pasta do Dropbear, a `ssh` e a `tls`, lado a lado. Lá, como
root:

    sh /usr/local/src/ssh/build.sh /usr/local/src/dropbear-2026.95
    cp /usr/local/src/dropbear-2026.95/dbclient \
       /usr/local/src/dropbear-2026.95/dropbearkey /usr/local/bin
    rhrand-init                     # uma vez por usuário

## Usar

    mkdir -p ~/.ssh
    dbclient usuario@servidor
    dbclient -p 2222 usuario@servidor 'comando'
    dropbearkey -t ed25519 -f ~/.ssh/id_dropbear   # a parte pública é impressa

Na primeira conexão o `dbclient` mostra a impressão digital da chave do servidor
e pergunta; **confira antes de responder**. `-y` aceita uma chave desconhecida
sem perguntar; uma chave que mudou continua recusada.

## Algoritmos

- troca de chaves: curve25519, ou diffie-hellman group14 com SHA-256;
- chaves: ed25519, ECDSA, RSA com SHA-256;
- cifras: chacha20-poly1305, AES-128/256-CTR com HMAC-SHA-256.

Ficaram de fora a troca pós-quântica (ML-KEM e sntrup, escritas em C99), as
chaves de segurança FIDO, o encaminhamento do agente, a compressão e o servidor.

## Testado no 86Box, contra o OpenSSH 10.6

Chave ed25519, as três cifras, comando remoto, sessão interativa com terminal
(tamanho da janela, Ctrl-C, código de saída), recusa de chave de servidor
trocada e de chave de usuário não autorizada, 4 MB conferidos byte a byte: cerca
de 1,8 MB/s com chacha20 e 1,3 MB/s com AES-128, num Pentium II 300 emulado.

Não testado: entrar com senha, redirecionamento de portas, `-J`, chaves de
usuário RSA ou ECDSA, mudança de tamanho da janela durante a sessão, o servidor
Dropbear e o hardware real.
