# Navegador: Links gráfico

Quem quer só o navegador encontra tudo em
[links-rhapsody](https://github.com/eliel9012/links-rhapsody). O trabalho é feito
aqui, e `tools/exporta-navegador.sh` copia para lá.

[Links](http://links.twibright.com/) 2.30 com janela e barra próprias do
Rhapsody (AppKit) e HTTPS pelo [BearSSL](../tls). Abre sites de hoje que funcionem sem
JavaScript: Wikipédia, DuckDuckGo Lite, CNN Lite, NPR em texto, FrogFind.

![Wikipédia no Links](../docs/img/links-wikipedia.png)

## Instalar

1. No Mac: `sh browser/fetch.sh /tmp/links-src`. Baixa Links, zlib, libpng e
   libjpeg e confere os SHA-256.
2. Leve para `/usr/local/src` da DR2 as pastas `browser`, `tls` e `links-src`.
   O [`tls`](../tls) precisa estar instalado antes.
3. No Rhapsody, como root:

```sh
sh /usr/local/src/browser/build.sh /usr/local/src/links-src install
```

4. Cada usuário roda uma vez `/usr/local/bin/rhrand-init` no Terminal.
5. Acerte o relógio. Com a data errada, nenhum site HTTPS abre.

O programa fica em `/Local/Applications/Links.app`.

## Usar

| Tecla | Ação |
|---|---|
| Command-L | ir ao campo de endereço, que também busca; Esc desiste |
| Command-[ e Command-] | voltar e avançar |
| Command-R | recarregar |
| Command-F | procurar na página |
| Command-= e Command-- | tamanho do texto |
| Command-B | favoritos |
| Command-Shift-H | página inicial |
| Esc | menu do Links |

Control com clique abre o menu do link. Os downloads vão para a pasta do usuário.

## Limites

- Sem JavaScript, quase sem CSS e sem TLS 1.3.
- Certificado vencido, de outro site ou desconhecido bloqueia a página, sem
  opção de ignorar. A revogação de certificados não é verificada.
- A roda do mouse não funciona na DR2.

## Testado no 86Box, em 22/12/2026

Páginas HTTPS com imagens, gzip, formulário com acentos, download conferido por
`cksum`, copiar e colar, busca na página, menus, redimensionar e sair. Recusou
certificados vencido, de outro nome e autoassinado.
Doze artigos grandes da Wikipédia seguidos: a memória chegou a 42 MB e parou de
crescer. Para isso o Links guarda pronta só 1 página, em vez de 5; com 5 passava
de 60 MB. O limite muda no menu do Links, em Configuração.

Não testado no CF-27.

## Licenças

O Links é GPL 2 ou posterior, e os arquivos em `src/` também. zlib, libpng,
libjpeg e BearSSL têm licenças próprias, permissivas. Nenhum desses códigos está
no repositório; só as correções em `patches/`.
