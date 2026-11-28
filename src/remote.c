/*
 * Changhong TV remote controller
 *
 * Telecomando via rete locale per smart TV Changhong. Sostituisce la parte "telecomando"
 * dell'app ufficiale iSmartPhoneClient 3.0.012 (pacchetto com.changhong.emscreensynergy),
 * che non si installa sui telefoni Android recenti.
 *
 * Questo file NON e' l'app originale modificata: e' un'app nuova. Dall'originale sono stati
 * ricavati, per analisi del binario, solo il protocollo di rete e i codici dei tasti:
 *   - protocollo IPP: dalla libreria nativa lib/armeabi/libIppCore.so (ARM 32 bit, Thumb),
 *     funzioni gen_package, fnTVSetKey, fnSendHeart, net_mainloop, net_analyseUdp,
 *     net_ConnectDevice, thread_run_broadcast / thread_run_mutlicast;
 *   - codici dei tasti: dal codice Java (classes.dex), classi mainui/ac (tastiera principale),
 *     widget/ChVirtualDigitalKeyBoard (tastierino), mainui/af (tasti colorati), con i nomi
 *     dei pulsanti presi da resources.arsc.
 *
 * Differenze rispetto all'app originale:
 *   1. Architettura: codice C nativo per arm64-v8a, senza Java (android.app.NativeActivity).
 *      L'originale aveva le librerie solo per armeabi (32 bit), non caricabili sui telefoni
 *      solo 64 bit come i Samsung dalla serie S24 in poi.
 *   2. Target SDK 29 (originale: 18). Android 14+ rifiuta l'installazione di app con target < 23/24.
 *   3. Funzioni rimosse: mirroring dello schermo (libmsimview), ricerca vocale (libyzs_usc),
 *      guida TV, canali, condivisione file, account Changhong. Resta solo il telecomando.
 *   4. Il tasto SORGENTE invia il codice del tasto Home (4124), come il pulsante Home
 *      dell'originale: sulla TV apre la schermata di scelta dell'ingresso (TV, HDMI, AV...).
 *      Il pulsante HOME separato e' stato tolto perche' sarebbe un doppione.
 *   5. Aggiunte: ricerca di riserva con scansione TCP della rete /24 se la TV non risponde
 *      alla sonda UDP; memorizzazione dell'IP dell'ultima TV; ripetizione automatica di
 *      volume/canali/frecce tenendo premuto; tasti volume del telefono -> volume della TV;
 *      tocco sulla riga di stato per ritentare la connessione.
 *   6. Interfaccia disegnata a mano nel buffer della finestra (font bitmap 5x7 in font.h),
 *      perche' senza Java non ci sono widget Android.
 *
 * Compilazione senza Android SDK/NDK: le dichiarazioni necessarie sono in plat.h e il link
 * avviene contro librerie "stub" (vedi build/). host.c compila lo stesso file su PC per i test.
 */
#include "plat.h"
#include "font.h"

#ifdef HOST
int printf(const char *, ...);
#define LOG(...) (printf(__VA_ARGS__), printf("\n"))
#else
#define LOG(...) __android_log_print(4, "TVRemote", __VA_ARGS__)
#endif

/* ===================== protocollo ===================== */
/* Porte ricavate da libIppCore.so: 12426 = 0x308a (thread_run_broadcast), 9988 = 0x2704
   (net_RecvUdpInit in net_mainloop), 8801 = 0x2261 (net_ConnectDevice per TV di tipo 0x101/0x104). */
#define DISC_PORT 12426   /* sonda "AIIP" del telefono */
#define REPLY_PORT 9988   /* la TV risponde qui */
#define TV_PORT 8801      /* TCP comandi */

/* Codici tasto inviati dall'app originale con LANTvControl.setTVKey(codice, -1).
   Alcuni coincidono con i KEYCODE Android (4, 19-23, 164), gli altri sono codici Changhong.
   Corrispondenza pulsante -> codice presa dalla tabella in mainui/ac.c(int):
   indice 0 onoff=45, 1 home=4124, 2 menu=4126, 3 exit=4, 4 back=4129, 6/7 program+/-=3002/3003,
   8/9 volume+/-=3004/3005, 10 mute=164. Tastierino: 1-9 = 5011-5019, 0 = 5010, del = 5021,
   ok = 23. Tasti colorati rosso/verde/giallo/blu = 2011-2014. */

enum {
    K_POWER = 45, K_HOME = 4124, K_MENU = 4126, K_EXIT = 4, K_BACK = 4129,
    K_CHUP = 3002, K_CHDN = 3003, K_VOLUP = 3004, K_VOLDN = 3005, K_MUTE = 164,
    K_UP = 19, K_DOWN = 20, K_LEFT = 21, K_RIGHT = 22, K_OK = 23,
    K_D0 = 5010, K_DEL = 5021, K_RED = 2011, K_GREEN = 2012, K_YELLOW = 2013, K_BLUE = 2014
};


/* Come gen_package() in libIppCore.so: pacchetto lungo payload + 0x47 byte.
   A5 A5 A5 | lunghezza totale 32 bit LE | zeri | payload all'offset 0x32 | zeri |
   ultimo byte = somma (mod 256) di tutti i byte precedenti. Nessuna cifratura. */
static int build_pkt(uint8_t *out, const uint8_t *pl, int n)
{
    int total = n + 0x47, i;
    unsigned sum = 0;
    memset(out, 0, total);
    out[0] = out[1] = out[2] = 0xA5;
    out[3] = total & 0xff; out[4] = (total >> 8) & 0xff; out[5] = (total >> 16) & 0xff; out[6] = total >> 24;
    memcpy(out + 0x32, pl, n);
    for (i = 0; i < n + 0x46; i++) sum += out[i];
    out[n + 0x46] = sum & 0xff;
    return total;
}

/* Come fnTVSetKey(): payload di 14 byte 07 09 01 02 05 | codice 32 bit LE | 05 | valore 32 bit.
   L'app originale passa sempre -1 come valore. */
static int build_key(uint8_t *out, int key)
{
    uint8_t pl[14] = {7, 9, 1, 2, 5, 0, 0, 0, 0, 5, 0xff, 0xff, 0xff, 0xff};
    pl[5] = key & 0xff; pl[6] = (key >> 8) & 0xff; pl[7] = (key >> 16) & 0xff; pl[8] = (key >> 24) & 0xff;
    return build_pkt(out, pl, 14);
}

/* Come fnSendHeart(): payload EE 'HEART', inviato ogni 5 s sulla connessione TCP. */
static int build_heart(uint8_t *out)
{
    static const uint8_t pl[6] = {0xEE, 'H', 'E', 'A', 'R', 'T'};
    return build_pkt(out, pl, 6);
}

/* ===================== stato condiviso ===================== */
static pthread_mutex_t g_mx;
static char g_status[96] = "AVVIO...";
static int g_connected;
static int g_queue[64];
static int g_qh, g_qt;
static volatile int g_held = -1;
static volatile long g_held_t0, g_held_last;
static volatile int g_running = 1, g_thread_alive, g_rescan;
static int g_wake[2] = {-1, -1};
static char g_ipfile[300];

static long now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static void wake_ui(void)
{
    char c = 1;
    if (g_wake[1] >= 0) write(g_wake[1], &c, 1);
}

static void set_status(int connected, const char *s)
{
    pthread_mutex_lock(&g_mx);
    g_connected = connected;
    snprintf(g_status, sizeof g_status, "%s", s);
    pthread_mutex_unlock(&g_mx);
    LOG("stato: %s", s);
    wake_ui();
}

static void push_key(int k)
{
    pthread_mutex_lock(&g_mx);
    int n = (g_qt + 1) % 64;
    if (n != g_qh) { g_queue[g_qt] = k; g_qt = n; }
    pthread_mutex_unlock(&g_mx);
}

#define NO_KEY (-1000)
static int pop_key(void)
{
    int k = NO_KEY;
    pthread_mutex_lock(&g_mx);
    if (g_qh != g_qt) { k = g_queue[g_qh]; g_qh = (g_qh + 1) % 64; }
    pthread_mutex_unlock(&g_mx);
    return k;
}

static void fmt_ip(char *b, int n, uint32_t ip)
{
    snprintf(b, n, "%u.%u.%u.%u", ip & 255, (ip >> 8) & 255, (ip >> 16) & 255, ip >> 24);
}

/* ===================== rete ===================== */
static void set_nb(int fd, int on)
{
    int fl = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, on ? (fl | O_NONBLOCK) : (fl & ~O_NONBLOCK));
}

static struct sockaddr_in sin_(uint32_t ip, int port)
{
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET; a.sin_port = htons_(port); a.sin_addr = ip;
    return a;
}

static int local_if(uint32_t *ip, uint32_t *mask)
{
    struct ifaddrs *l = NULL, *p;
    int found = 0;
    if (getifaddrs(&l) != 0) return 0;
    for (p = l; p; p = p->ifa_next) {
        if (!p->ifa_addr || p->ifa_addr->sa_family != AF_INET) continue;
        if (!(p->ifa_flags & IFF_UP) || (p->ifa_flags & IFF_LOOPBACK)) continue;
        int pref = p->ifa_name && (!strncmp(p->ifa_name, "wlan", 4) || !strncmp(p->ifa_name, "eth", 3));
        if (found && !pref) continue;
        *ip = ((struct sockaddr_in *)p->ifa_addr)->sin_addr;
        *mask = p->ifa_netmask ? ((struct sockaddr_in *)p->ifa_netmask)->sin_addr : ip4(255, 255, 255, 0);
        found = pref ? 2 : 1;
        if (pref) break;
    }
    freeifaddrs(l);
    return found;
}

static int tcp_connect(uint32_t ip, int ms)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0), err = 0;
    socklen_t el = sizeof err;
    if (fd < 0) return -1;
    set_nb(fd, 1);
    struct sockaddr_in a = sin_(ip, TV_PORT);
    if (connect(fd, (struct sockaddr *)&a, sizeof a) < 0 && errno != EINPROGRESS) { close(fd); return -1; }
    struct pollfd pf = {fd, POLLOUT, 0};
    if (poll(&pf, 1, ms) <= 0) { close(fd); return -1; }
    getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &el);
    if (err) { close(fd); return -1; }
    int one = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    return fd;
}

/* Ricerca della TV come nell'originale:
   - thread_run_broadcast / thread_run_mutlicast inviano A5 A5 08 00 "AIIP" sulla porta 12426,
     in broadcast e al gruppo multicast 239.200.201.202;
   - net_mainloop ascolta sulla porta 9988 (anche nel gruppo 239.201.202.203) e net_analyseUdp
     accetta risposte A5 A5 | lunghezza 16 bit | IP | id 16 bit | tipo 16 bit, con tipo 0x101 o 0x104.
   Differenza: qui sonda e ascolto usano lo stesso socket (porta 9988), cosi' funziona sia se la
   TV risponde alla porta 9988 sia se risponde alla porta di origine; si accetta anche tipo 0. */
static uint32_t discover(uint32_t myip, uint32_t mask)
{
    static const uint8_t probe[8] = {0xA5, 0xA5, 8, 0, 'A', 'I', 'I', 'P'};
    uint8_t buf[512];
    uint32_t found = 0;
    int one = 1, ttl = 4, round;
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return 0;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &one, sizeof one);
    setsockopt(fd, IPPROTO_IP, IP_MULTICAST_TTL, &ttl, sizeof ttl);
    struct sockaddr_in me = sin_(0, REPLY_PORT);
    if (bind(fd, (struct sockaddr *)&me, sizeof me) < 0) LOG("bind 9988 fallito errno %d", errno);
    struct ip_mreq mr = {ip4(239, 201, 202, 203), myip};
    setsockopt(fd, IPPROTO_IP, IP_ADD_MEMBERSHIP, &mr, sizeof mr);

    uint32_t dests[3] = {ip4(255, 255, 255, 255), (myip & mask) | ~mask, ip4(239, 200, 201, 202)};
    for (round = 0; round < 3 && !found && g_running && !g_rescan; round++) {
        int i;
        for (i = 0; i < 3; i++) {
            struct sockaddr_in d = sin_(dests[i], DISC_PORT);
            sendto(fd, probe, sizeof probe, 0, (struct sockaddr *)&d, sizeof d);
        }
        long end = now_ms() + 1200;
        while (!found && now_ms() < end) {
            struct pollfd pf = {fd, POLLIN, 0};
            if (poll(&pf, 1, 200) <= 0) continue;
            struct sockaddr_in from;
            socklen_t fl = sizeof from;
            int n = recvfrom(fd, buf, sizeof buf, MSG_DONTWAIT, (struct sockaddr *)&from, &fl);
            if (n < 12 || buf[0] != 0xA5 || buf[1] != 0xA5) continue;
            if (buf[4] == 'A' && buf[5] == 'I' && buf[6] == 'I' && buf[7] == 'P') continue; /* la nostra sonda */
            int type = buf[10] | buf[11] << 8;
            LOG("risposta UDP tipo 0x%x len %d", type, n);
            if (type == 0x104 || type == 0x101 || type == 0) found = from.sin_addr;
        }
    }
    close(fd);
    return found;
}

/* AGGIUNTA, non presente nell'originale: se la sonda UDP non ha risposta (multicast filtrato
   dal router o dal telefono), prova la porta TCP 8801 su tutti gli indirizzi della /24. */
static int scan(uint32_t myip, uint32_t *tvip)
{
    int base, b;
    uint32_t net = myip & ip4(255, 255, 255, 0);
    for (base = 1; base < 255 && g_running && !g_rescan; base += 64) {
        struct pollfd pf[64];
        uint32_t ips[64];
        int n = 0, i;
        for (b = base; b < base + 64 && b < 255; b++) {
            uint32_t ip = net | ((uint32_t)b << 24);
            if (ip == myip) continue;
            int fd = socket(AF_INET, SOCK_STREAM, 0);
            if (fd < 0) continue;
            set_nb(fd, 1);
            struct sockaddr_in a = sin_(ip, TV_PORT);
            if (connect(fd, (struct sockaddr *)&a, sizeof a) < 0 && errno != EINPROGRESS) { close(fd); continue; }
            pf[n].fd = fd; pf[n].events = POLLOUT; pf[n].revents = 0; ips[n++] = ip;
        }
        long end = now_ms() + 900;
        int got = -1;
        while (got < 0 && now_ms() < end) {
            if (poll(pf, n, 150) <= 0) continue;
            for (i = 0; i < n; i++) {
                if (pf[i].fd < 0 || !pf[i].revents) continue;
                int err = 1; socklen_t el = sizeof err;
                getsockopt(pf[i].fd, SOL_SOCKET, SO_ERROR, &err, &el);
                if (!err && (pf[i].revents & POLLOUT)) { got = i; break; }
                close(pf[i].fd); pf[i].fd = -1;
            }
        }
        for (i = 0; i < n; i++) if (pf[i].fd >= 0 && i != got) close(pf[i].fd);
        if (got >= 0) {
            *tvip = ips[got];
            int one = 1;
            setsockopt(pf[got].fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
            return pf[got].fd;
        }
    }
    return -1;
}

static int send_all(int fd, const uint8_t *p, int n)
{
    long end = now_ms() + 2000;
    while (n > 0) {
        int r = send(fd, p, n, MSG_NOSIGNAL | MSG_DONTWAIT);
        if (r > 0) { p += r; n -= r; continue; }
        if (r < 0 && (errno == EAGAIN || errno == EINTR) && now_ms() < end) {
            struct pollfd pf = {fd, POLLOUT, 0};
            poll(&pf, 1, 100);
            continue;
        }
        return -1;
    }
    return 0;
}

static int send_key(int fd, int key)
{
    uint8_t pkt[0x60];
    int n = build_key(pkt, key);
    LOG("tasto %d", key);
    return send_all(fd, pkt, n);
}


/* Sessione TCP: invio dei tasti in coda, heartbeat ogni 5 s come l'originale.
   AGGIUNTA: ripetizione dei tasti tenuti premuti (l'originale la faceva solo per il volume). */
static void session(int fd)
{
    uint8_t buf[2048], hb[0x60];
    int hbn = build_heart(hb);
    long last_hb = 0;
    while (g_running && !g_rescan) {
        int k;
        while ((k = pop_key()) != NO_KEY) {
            if (send_key(fd, k) < 0) return;
        }
        long t = now_ms();
        int h = g_held;
        if (h >= 0 && t - g_held_t0 > 450 && t - g_held_last > 140) {
            g_held_last = t;
            if (send_key(fd, h) < 0) return;
        }
        if (t - last_hb >= 5000) {
            last_hb = t;
            if (send_all(fd, hb, hbn) < 0) return;
        }
        struct pollfd pf = {fd, POLLIN, 0};
        if (poll(&pf, 1, 30) > 0) {
            if (pf.revents & (POLLERR | POLLHUP)) return;
            int r = recv(fd, buf, sizeof buf, MSG_DONTWAIT);
            if (r == 0) return;
            if (r < 0 && errno != EAGAIN && errno != EINTR) return;
        }
    }
}

/* AGGIUNTA: IP dell'ultima TV trovata, provato per primo all'avvio successivo. */
static uint32_t load_ip(void)
{
    char b[16] = {0};
    int fd = open(g_ipfile, O_RDONLY), a, n = 0, v = 0;
    uint32_t ip = 0;
    if (fd < 0) return 0;
    read(fd, b, 15);
    close(fd);
    for (a = 0; a < 16 && n < 4; a++) {
        if (b[a] >= '0' && b[a] <= '9') v = v * 10 + b[a] - '0';
        else { ip |= (uint32_t)(v & 255) << (8 * n); n++; v = 0; if (!b[a]) break; }
    }
    return n == 4 ? ip : 0;
}

static void save_ip(uint32_t ip)
{
    char b[20];
    if (!g_ipfile[0]) return;
    fmt_ip(b, sizeof b, ip);
    int fd = open(g_ipfile, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) return;
    write(fd, b, strlen(b) + 1);
    close(fd);
}

static void *net_thread(void *arg)
{
    (void)arg;
    char s[96], ipb[20];
    while (g_running) {
        uint32_t myip = 0, mask = 0, tv = 0;
        int fd = -1;
        g_rescan = 0;
        if (!local_if(&myip, &mask)) {
            set_status(0, "NESSUNA RETE WI-FI");
            usleep(2000000);
            continue;
        }
        uint32_t saved = load_ip();
        if (saved) {
            fmt_ip(ipb, sizeof ipb, saved);
            snprintf(s, sizeof s, "CONNESSIONE A %s...", ipb);
            set_status(0, s);
            fd = tcp_connect(saved, 1500);
            if (fd >= 0) tv = saved;
        }
        if (fd < 0) {
            set_status(0, "RICERCA TV...");
            tv = discover(myip, mask);
            if (tv) fd = tcp_connect(tv, 2000);
        }
        if (fd < 0 && !g_rescan) {
            set_status(0, "RICERCA TV (SCANSIONE RETE)...");
            fd = scan(myip, &tv);
        }
        if (fd < 0) {
            if (!g_rescan) {
                set_status(0, "TV NON TROVATA - TOCCA PER RIPROVARE");
                long end = now_ms() + 8000;
                while (g_running && !g_rescan && now_ms() < end) usleep(100000);
            }
            continue;
        }
        save_ip(tv);
        fmt_ip(ipb, sizeof ipb, tv);
        snprintf(s, sizeof s, "CONNESSO A %s", ipb);
        set_status(1, s);
        pthread_mutex_lock(&g_mx); g_qh = g_qt = 0; pthread_mutex_unlock(&g_mx);
        session(fd);
        close(fd);
        if (g_running) set_status(0, "CONNESSIONE PERSA");
    }
    g_thread_alive = 0;
    return NULL;
}

static void start_net(void)
{
    pthread_t t;
    g_running = 1;
    if (g_thread_alive) return;
    g_thread_alive = 1;
    if (pthread_create(&t, NULL, net_thread, NULL) == 0) pthread_detach(t);
    else g_thread_alive = 0;
}

/* ===================== interfaccia =====================
   Nuova: disegno diretto nel buffer RGBX della finestra. Disposizione dei tasti propria,
   non copiata dall'originale. */
#define RGB(r, g, b) ((uint32_t)(r) | (uint32_t)(g) << 8 | (uint32_t)(b) << 16 | 0xff000000u)
enum { SH_RECT, SH_CIRCLE, SH_UP, SH_DOWN, SH_LEFT, SH_RIGHT, SH_STATUS };
typedef struct { int x, y, w, h, key, shape, repeat; const char *label; uint32_t bg, fg; } Btn;
static Btn g_btn[48];
static int g_nbtn, g_lw, g_lh, g_pressed = -1;

typedef struct { uint32_t *p; int w, h, stride; } Canvas;

static void add(int x, int y, int w, int h, int key, int shape, int rep, const char *l, uint32_t bg, uint32_t fg)
{
    Btn *b = &g_btn[g_nbtn++];
    b->x = x; b->y = y; b->w = w; b->h = h; b->key = key; b->shape = shape; b->repeat = rep;
    b->label = l; b->bg = bg; b->fg = fg;
}

static void layout(int W, int H)
{
    const uint32_t BG = RGB(44, 49, 58), FG = RGB(235, 238, 242);
    int m = W / 22, cw = W - 2 * m;
    float u = (float)(H - 2 * m) / 14.6f;
    int pad = (int)(u * 0.09f) + 2;
    float y = m;
    int i, c;
    g_nbtn = 0; g_lw = W; g_lh = H;
#define ROW(hu) (y += (hu) * u)
    /* stato (toccare = nuova ricerca) */
    add(m, (int)y, cw, (int)(1.4f * u) - pad, -1, SH_STATUS, 0, "", RGB(24, 28, 34), FG);
    ROW(1.6f);
    /* accensione, sorgente, muto. SORGENTE = tasto Home (4124): sulla TV apre la schermata
       di selezione dell'ingresso, come il pulsante Home dell'app originale */
    {
        static const char *L[3] = {"ON/OFF", "SORGENTE", "MUTO"};
        static const int K[3] = {K_POWER, K_HOME, K_MUTE};
        int w = cw / 3;
        for (i = 0; i < 3; i++)
            add(m + i * w + pad / 2, (int)y, w - pad, (int)u - pad, K[i], SH_RECT, 0, L[i],
                i == 0 ? RGB(178, 42, 42) : i == 1 ? RGB(60, 70, 100) : BG, FG);
    }
    ROW(1.35f);
    /* croce direzionale */
    {
        int s = (int)(u * 1.05f), x0;
        if (3 * s > cw) s = cw / 3;
        x0 = m + (cw - 3 * s) / 2;
        add(x0 + s, (int)y, s - pad, s - pad, K_UP, SH_UP, 1, "", BG, FG);
        add(x0, (int)y + s, s - pad, s - pad, K_LEFT, SH_LEFT, 1, "", BG, FG);
        add(x0 + s, (int)y + s, s - pad, s - pad, K_OK, SH_CIRCLE, 0, "OK", RGB(52, 98, 196), FG);
        add(x0 + 2 * s, (int)y + s, s - pad, s - pad, K_RIGHT, SH_RIGHT, 1, "", BG, FG);
        add(x0 + s, (int)y + 2 * s, s - pad, s - pad, K_DOWN, SH_DOWN, 1, "", BG, FG);
        y += 3 * s + 0.3f * u;
    }
    /* menu, indietro, esci */
    {
        static const char *L[3] = {"MENU", "INDIETRO", "ESCI"};
        static const int K[3] = {K_MENU, K_BACK, K_EXIT};
        int w = cw / 3;
        for (i = 0; i < 3; i++)
            add(m + i * w + pad / 2, (int)y, w - pad, (int)u - pad, K[i], SH_RECT, 0, L[i], BG, FG);
    }
    ROW(1.0f);
    /* volume / canali */
    add(m + pad / 2, (int)y, cw / 2 - pad, (int)u - pad, K_VOLUP, SH_RECT, 1, "VOL +", BG, FG);
    add(m + cw / 2 + pad / 2, (int)y, cw / 2 - pad, (int)u - pad, K_CHUP, SH_RECT, 1, "CH +", BG, FG);
    ROW(1.0f);
    add(m + pad / 2, (int)y, cw / 2 - pad, (int)u - pad, K_VOLDN, SH_RECT, 1, "VOL -", BG, FG);
    add(m + cw / 2 + pad / 2, (int)y, cw / 2 - pad, (int)u - pad, K_CHDN, SH_RECT, 1, "CH -", BG, FG);
    ROW(1.3f);
    /* tastierino */
    {
        static const char *D[12] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "CANC", "0", "OK"};
        static const int DK[12] = {5011, 5012, 5013, 5014, 5015, 5016, 5017, 5018, 5019, K_DEL, K_D0, K_OK};
        int w = cw / 3;
        for (i = 0; i < 12; i++) {
            c = i % 3;
            add(m + c * w + pad / 2, (int)(y + (i / 3) * 0.9f * u), w - pad, (int)(0.9f * u) - pad, DK[i], SH_RECT, 0, D[i],
                RGB(36, 40, 48), FG);
        }
        ROW(3.6f + 0.3f);
    }
    /* tasti colorati */
    {
        static const uint32_t C[4] = {RGB(200, 45, 45), RGB(40, 160, 70), RGB(220, 190, 40), RGB(45, 95, 210)};
        static const int CK[4] = {K_RED, K_GREEN, K_YELLOW, K_BLUE};
        int w = cw / 4;
        for (i = 0; i < 4; i++)
            add(m + i * w + pad / 2, (int)y, w - pad, (int)(0.7f * u) - pad, CK[i], SH_RECT, 0, "", C[i], FG);
    }
#undef ROW
}

static void hline(Canvas *c, int x0, int x1, int y, uint32_t col)
{
    if (y < 0 || y >= c->h) return;
    if (x0 < 0) x0 = 0;
    if (x1 > c->w) x1 = c->w;
    uint32_t *p = c->p + (long)y * c->stride;
    for (int x = x0; x < x1; x++) p[x] = col;
}

static int isqrt_(int v)
{
    int r = 0;
    while ((r + 1) * (r + 1) <= v) r++;
    return r;
}

static void rrect(Canvas *c, int x, int y, int w, int h, int r, uint32_t col)
{
    if (r * 2 > h) r = h / 2;
    if (r * 2 > w) r = w / 2;
    for (int j = 0; j < h; j++) {
        int in = 0, dy = -1;
        if (j < r) dy = r - j;
        else if (j >= h - r) dy = j - (h - r - 1);
        if (dy >= 0) in = r - isqrt_(r * r - dy * dy);
        hline(c, x + in, x + w - in, y + j, col);
    }
}

static void tri(Canvas *c, int cx, int cy, int s, int dir, uint32_t col)
{
    /* triangolo isoscele di lato ~s, punta nella direzione indicata */
    for (int k = 0; k < s; k++) {
        int half = k / 2 + 1;
        int t = k - s / 2;
        if (dir == SH_UP) hline(c, cx - half, cx + half, cy + t, col);
        if (dir == SH_DOWN) hline(c, cx - half, cx + half, cy - t, col);
        if (dir == SH_LEFT) for (int q = -half; q < half; q++) hline(c, cx + t, cx + t + 1, cy + q, col);
        if (dir == SH_RIGHT) for (int q = -half; q < half; q++) hline(c, cx - t, cx - t + 1, cy + q, col);
    }
}

static int glyph(char ch)
{
    for (int i = 0; FONT_CHARS[i]; i++) if (FONT_CHARS[i] == ch) return i;
    return 0;
}

static void text(Canvas *c, int cx, int cy, const char *s, int sc, uint32_t col)
{
    int n = strlen(s), x0 = cx - (n * 6 * sc - sc) / 2, y0 = cy - 7 * sc / 2;
    for (int i = 0; i < n; i++) {
        const unsigned char *g = FONT[glyph(s[i])];
        for (int ry = 0; ry < 7; ry++)
            for (int rx = 0; rx < 5; rx++)
                if (g[ry] & (16 >> rx))
                    for (int yy = 0; yy < sc; yy++)
                        hline(c, x0 + i * 6 * sc + rx * sc, x0 + i * 6 * sc + rx * sc + sc, y0 + ry * sc + yy, col);
    }
}

static int fit_scale(const char *s, int w, int h, float frac)
{
    int n = strlen(s), sc = (int)(h * frac / 7);
    if (n && sc * 6 * n > w * 0.86f) sc = (int)(w * 0.86f / (6 * n));
    return sc < 1 ? 1 : sc;
}

static uint32_t lighten(uint32_t c)
{
    int r = c & 255, g = (c >> 8) & 255, b = (c >> 16) & 255;
    r += (255 - r) / 3; g += (255 - g) / 3; b += (255 - b) / 3;
    return RGB(r, g, b);
}

static void draw(Canvas *c)
{
    int i;
    char st[96];
    int conn;
    if (c->w != g_lw || c->h != g_lh) layout(c->w, c->h);
    for (i = 0; i < c->h; i++) hline(c, 0, c->w, i, RGB(16, 18, 22));
    pthread_mutex_lock(&g_mx);
    memcpy(st, g_status, sizeof st);
    conn = g_connected;
    pthread_mutex_unlock(&g_mx);
    for (i = 0; i < g_nbtn; i++) {
        Btn *b = &g_btn[i];
        uint32_t bg = (i == g_pressed) ? lighten(b->bg) : b->bg;
        int cx = b->x + b->w / 2, cy = b->y + b->h / 2;
        if (b->shape == SH_CIRCLE) rrect(c, b->x, b->y, b->w, b->h, b->w / 2, bg);
        else rrect(c, b->x, b->y, b->w, b->h, b->h / 5, bg);
        if (b->shape >= SH_UP && b->shape <= SH_RIGHT) tri(c, cx, cy, b->h * 2 / 5, b->shape, b->fg);
        if (b->shape == SH_STATUS) {
            int sc = fit_scale("CHANGHONG TV REMOTE CONTROLLER", b->w, b->h / 2, 0.55f);
            text(c, cx, b->y + b->h * 3 / 10, "CHANGHONG TV REMOTE CONTROLLER", sc, RGB(150, 158, 170));
            sc = fit_scale(st, b->w, b->h / 2, 0.6f);
            text(c, cx, b->y + b->h * 7 / 10, st, sc, conn ? RGB(90, 210, 120) : RGB(240, 190, 80));
        } else if (b->label[0]) {
            int sc = fit_scale(b->label, b->w, b->h, 0.42f), j;
            for (j = 0; j < g_nbtn; j++) /* stessa dimensione per tutti i tasti della riga */
                if (g_btn[j].y == b->y && g_btn[j].label[0] && g_btn[j].shape == SH_RECT && b->shape == SH_RECT) {
                    int s2 = fit_scale(g_btn[j].label, g_btn[j].w, g_btn[j].h, 0.42f);
                    if (s2 < sc) sc = s2;
                }
            text(c, cx, cy, b->label, sc, b->fg);
        }
    }
}

static int hit(float x, float y)
{
    for (int i = 0; i < g_nbtn; i++) {
        Btn *b = &g_btn[i];
        if (x >= b->x && x < b->x + b->w && y >= b->y && y < b->y + b->h) return i;
    }
    return -1;
}

static void touch_down(float x, float y)
{
    int i = hit(x, y);
    g_pressed = i;
    if (i < 0) return;
    if (g_btn[i].shape == SH_STATUS) { g_rescan = 1; return; }
    push_key(g_btn[i].key);
    if (g_btn[i].repeat) { g_held_t0 = g_held_last = now_ms(); g_held = g_btn[i].key; }
}

static void touch_up(void)
{
    g_pressed = -1;
    g_held = -1;
}

static void touch_cancel(void) { touch_up(); }

/* ===================== Android ===================== */
#ifndef HOST
static ANativeWindow *g_win;
static AInputQueue *g_inq;
static ANativeActivity *g_act;
static jobject g_mlock;

static void redraw(void)
{
    ANativeWindow_Buffer b;
    if (!g_win) return;
    if (ANativeWindow_lock(g_win, &b, NULL) != 0) return;
    Canvas c = {(uint32_t *)b.bits, b.width, b.height, b.stride};
    draw(&c);
    ANativeWindow_unlockAndPost(g_win);
}

/* tabella JNI: indici della JNINativeInterface */
#define JNI(env, idx, T) ((T)((*(env))[idx]))
static int jni_ok(JNIEnv *e)
{
    if (JNI(e, 228, unsigned char (*)(JNIEnv *))(e)) { JNI(e, 17, void (*)(JNIEnv *))(e); return 0; }
    return 1;
}

/* WifiManager.MulticastLock: senza, molti telefoni scartano i pacchetti multicast */
static void multicast_lock(ANativeActivity *a, int acquire)
{
    JNIEnv *e = a->env;
    typedef jclass (*GOC)(JNIEnv *, jobject);
    typedef jmethodID (*GMID)(JNIEnv *, jclass, const char *, const char *);
    typedef jobject (*COMA)(JNIEnv *, jobject, jmethodID, const jvalue *);
    typedef void (*CVMA)(JNIEnv *, jobject, jmethodID, const jvalue *);
    typedef jstring (*NSU)(JNIEnv *, const char *);
    typedef jobject (*NGR)(JNIEnv *, jobject);
    typedef void (*DGR)(JNIEnv *, jobject);
    if (!acquire) {
        if (!g_mlock) return;
        jclass lc = JNI(e, 31, GOC)(e, g_mlock);
        jmethodID rel = JNI(e, 33, GMID)(e, lc, "release", "()V");
        if (rel) JNI(e, 63, CVMA)(e, g_mlock, rel, NULL);
        jni_ok(e);
        JNI(e, 22, DGR)(e, g_mlock);
        g_mlock = NULL;
        return;
    }
    if (g_mlock) return;
    jclass ac = JNI(e, 31, GOC)(e, a->clazz);
    jmethodID gac = JNI(e, 33, GMID)(e, ac, "getApplicationContext", "()Landroid/content/Context;");
    if (!jni_ok(e) || !gac) return;
    jobject ctx = JNI(e, 36, COMA)(e, a->clazz, gac, NULL);
    if (!jni_ok(e) || !ctx) return;
    jclass cc = JNI(e, 31, GOC)(e, ctx);
    jmethodID gss = JNI(e, 33, GMID)(e, cc, "getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;");
    if (!jni_ok(e) || !gss) return;
    jvalue v[1];
    v[0].l = JNI(e, 167, NSU)(e, "wifi");
    jobject wm = JNI(e, 36, COMA)(e, ctx, gss, v);
    if (!jni_ok(e) || !wm) return;
    jclass wc = JNI(e, 31, GOC)(e, wm);
    jmethodID cml = JNI(e, 33, GMID)(e, wc, "createMulticastLock", "(Ljava/lang/String;)Landroid/net/wifi/WifiManager$MulticastLock;");
    if (!jni_ok(e) || !cml) return;
    v[0].l = JNI(e, 167, NSU)(e, "tvremote");
    jobject lock = JNI(e, 36, COMA)(e, wm, cml, v);
    if (!jni_ok(e) || !lock) return;
    jclass lc = JNI(e, 31, GOC)(e, lock);
    jmethodID acq = JNI(e, 33, GMID)(e, lc, "acquire", "()V");
    if (!jni_ok(e) || !acq) return;
    JNI(e, 63, CVMA)(e, lock, acq, NULL);
    if (!jni_ok(e)) return;
    g_mlock = JNI(e, 21, NGR)(e, lock);
    LOG("multicast lock acquisito");
}

static int handle_event(AInputEvent *ev)
{
    int type = AInputEvent_getType(ev);
    if (type == AINPUT_EVENT_TYPE_MOTION) {
        int act = AMotionEvent_getAction(ev) & 0xff;
        if (act == 0) touch_down(AMotionEvent_getX(ev, 0), AMotionEvent_getY(ev, 0));
        else if (act == 1) touch_up();
        else if (act == 3) touch_cancel();
        else if (act == 2 && g_pressed >= 0 && hit(AMotionEvent_getX(ev, 0), AMotionEvent_getY(ev, 0)) != g_pressed) touch_cancel();
        else return 1;
        redraw();
        return 1;
    }
    if (type == AINPUT_EVENT_TYPE_KEY) {
        int kc = AKeyEvent_getKeyCode(ev), act = AKeyEvent_getAction(ev);
        if (kc == 24 || kc == 25) { /* tasti volume del telefono -> volume TV */
            if (act == 0) push_key(kc == 24 ? K_VOLUP : K_VOLDN);
            return 1;
        }
    }
    return 0;
}

static int on_input(int fd, int events, void *data)
{
    (void)fd; (void)events; (void)data;
    AInputEvent *ev = NULL;
    while (g_inq && AInputQueue_getEvent(g_inq, &ev) >= 0) {
        if (AInputQueue_preDispatchEvent(g_inq, ev)) continue;
        AInputQueue_finishEvent(g_inq, ev, handle_event(ev));
    }
    return 1;
}

static int on_wake(int fd, int events, void *data)
{
    (void)events; (void)data;
    char b[64];
    while (read(fd, b, sizeof b) > 0) {}
    redraw();
    return 1;
}

static void onWinCreated(ANativeActivity *a, ANativeWindow *w)
{
    (void)a;
    g_win = w;
    ANativeWindow_setBuffersGeometry(w, 0, 0, WINDOW_FORMAT_RGBX_8888);
    redraw();
}
static void onWinRedraw(ANativeActivity *a, ANativeWindow *w) { (void)a; (void)w; redraw(); }
static void onWinDestroyed(ANativeActivity *a, ANativeWindow *w) { (void)a; (void)w; g_win = NULL; }
static void onInQCreated(ANativeActivity *a, AInputQueue *q)
{
    (void)a;
    g_inq = q;
    AInputQueue_attachLooper(q, ALooper_forThread(), ALOOPER_POLL_CALLBACK, on_input, NULL);
}
static void onInQDestroyed(ANativeActivity *a, AInputQueue *q)
{
    (void)a;
    AInputQueue_detachLooper(q);
    g_inq = NULL;
}
static void onPause(ANativeActivity *a) { (void)a; touch_cancel(); }
static void onDestroy(ANativeActivity *a)
{
    g_running = 0;
    multicast_lock(a, 0);
    int r = g_wake[0], w = g_wake[1];
    g_wake[0] = g_wake[1] = -1;
    if (r >= 0) { ALooper_removeFd(ALooper_forThread(), r); close(r); close(w); }
    g_act = NULL;
}

__attribute__((visibility("default"))) void ANativeActivity_onCreate(ANativeActivity *a, void *saved, size_t savedSize)
{
    (void)saved; (void)savedSize;
    g_act = a;
    a->callbacks->onNativeWindowCreated = onWinCreated;
    a->callbacks->onNativeWindowResized = onWinRedraw;
    a->callbacks->onNativeWindowRedrawNeeded = onWinRedraw;
    a->callbacks->onNativeWindowDestroyed = onWinDestroyed;
    a->callbacks->onInputQueueCreated = onInQCreated;
    a->callbacks->onInputQueueDestroyed = onInQDestroyed;
    a->callbacks->onPause = onPause;
    a->callbacks->onDestroy = onDestroy;
    if (a->internalDataPath) snprintf(g_ipfile, sizeof g_ipfile, "%s/tv_ip", a->internalDataPath);
    if (pipe(g_wake) == 0) {
        fcntl(g_wake[0], F_SETFL, O_NONBLOCK);
        fcntl(g_wake[1], F_SETFL, O_NONBLOCK);
        ALooper_addFd(ALooper_forThread(), g_wake[0], ALOOPER_POLL_CALLBACK, ALOOPER_EVENT_INPUT, on_wake, NULL);
    }
    multicast_lock(a, 1);
    start_net();
}
#endif
