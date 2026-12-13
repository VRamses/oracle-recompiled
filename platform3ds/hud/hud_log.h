/*
 * hud_log.h - as ultimas linhas do log de boot desenhadas na tela de baixo.
 *
 * O log vai para sdmc:/gbrt-boot.log, mas cartao protegido contra escrita,
 * pasta que nao existe ou leitor que nao montou deixam o .cia sem nenhum canal
 * de diagnostico: ele volta para a tela inicial e nao sobra rastro. Este painel
 * mostra na propria tela as mesmas linhas, entao um print tirado com o celular
 * ja diz ate onde o boot chegou. Ele aparece nos primeiros segundos de todo
 * boot e depois sai de cena sozinho, para nao cobrir o menu de abas.
 *
 * Sem libctru: recebe um framebuffer RGB565 linear de 320x240, igual ao hud.c,
 * e por isso compila e roda no PC (hud_log_preview.c grava hud_log.bmp).
 */
#ifndef HUD_LOG_H
#define HUD_LOG_H

#include <stdint.h>

#define HUD_LOG_TEXTO   96   /* bytes por linha, com o terminador */
#define HUD_LOG_LINHAS  14   /* linhas que cabem na tela */

/* Desenha o painel sobre a tela inteira.
 *   linhas    ultimas linhas do log, da mais velha para a mais nova
 *   n         quantas linhas validas (0..HUD_LOG_LINHAS)
 *   cartao_ok 1 = o arquivo no cartao esta sendo escrito, 0 = so existe na RAM
 *   ms        tempo desde o inicio do boot, para o rodape mostrar a contagem
 * A ultima linha sai em amarelo: e a que responde "onde parou". */
void hud_log_render(uint16_t* fb, int w, int h,
                    const char linhas[][HUD_LOG_TEXTO], int n,
                    int cartao_ok, unsigned ms);

#endif /* HUD_LOG_H */
