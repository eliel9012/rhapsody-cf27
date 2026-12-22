# PPP na DR2

A DR2 prevê o PPP, com `ppp*` no `iftab` e o driver PortServer para discar, mas
não traz nem o módulo nem o programa. Aqui estão os dois, a partir do
[ppp 2.3.11](https://github.com/ppp-project/ppp):

- `kernel/`: o código do NetBSD 1.2 como módulo carregável;
- `pppd/` e `chat/`: os programas, com poucas mudanças;
- `dial/`: `discar` e `desligar`.

## Instalar

Ative o driver PortServer, compile no Rhapsody e instale como root:

```sh
(cd kernel && make) && (cd pppd && make) && sh ../net/dnsrelay/install.sh && sh install.sh
discar cuaa 5551234
desligar
```

Para provedores com login: `discar cuaa NÚMERO user LOGIN`, com a senha em
`/etc/ppp/pap-secrets`.

## Testado

No 86Box, em 22/12/2026, com [`tools/modem.c`](../tools/modem.c) no papel de
modem e provedor e a Ethernet desligada: discagem, endereço e DNS automáticos,
ping, página de um site real, desligar e discar de novo.

Falta testar: modem de verdade, a porta serial do CF-27, login PAP e CHAP e
compressão de cabeçalhos VJ. A compressão de dados (BSD, Deflate) não está
ligada. O módulo não pode ser descarregado sem reiniciar.

Cada arquivo mantém o seu aviso de copyright e licença.
