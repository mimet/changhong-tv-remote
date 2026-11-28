/* Banco di prova su PC: rende l'interfaccia in PPM e prova il protocollo contro una TV simulata. */
#define HOST 1
#include "remote.c"
int printf(const char *, ...);
int atoi(const char *);
int main(int argc, char **argv)
{
    if (argc > 1 && argv[1][0] == 'r') { /* render W H out.ppm [pressed] */
        int W = atoi(argv[2]), H = atoi(argv[3]);
        uint32_t *px = malloc((long)W * H * 4);
        Canvas c = {px, W, H, W};
        snprintf(g_status, sizeof g_status, "%s", argc > 6 ? argv[6] : "CONNESSO A 192.168.1.37");
        g_connected = argc > 6 ? 0 : 1;
        layout(W, H);
        if (argc > 5) g_pressed = atoi(argv[5]);
        draw(&c);
        int fd = open(argv[4], O_WRONLY | O_CREAT | O_TRUNC, 0644);
        char hdr[64];
        int n = snprintf(hdr, sizeof hdr, "P6 %d %d 255\n", W, H);
        write(fd, hdr, n);
        unsigned char *row = malloc(W * 3);
        for (int y = 0; y < H; y++) {
            for (int x = 0; x < W; x++) { uint32_t v = px[y * W + x]; row[3*x] = v; row[3*x+1] = v >> 8; row[3*x+2] = v >> 16; }
            write(fd, row, W * 3);
        }
        close(fd);
        return 0;
    }
    /* net: avvia il thread, preme alcuni tasti, attende */
    snprintf(g_ipfile, sizeof g_ipfile, "%s", argc > 2 ? argv[2] : "/nonexistent/x");
    start_net();
    for (int i = 0; i < 60 && !g_connected; i++) usleep(200000);
    printf("connected=%d status=%s\n", g_connected, g_status);
    int keys[] = {K_POWER, K_VOLUP, K_OK, 5013, K_RED};
    for (int i = 0; i < 5; i++) { push_key(keys[i]); usleep(100000); }
    g_held_t0 = g_held_last = now_ms(); g_held = K_VOLDN; usleep(1000000); g_held = -1;
    push_key(K_HOME); usleep(200000);
    usleep(5500000);
    g_running = 0;
    usleep(300000);
    return 0;
}
