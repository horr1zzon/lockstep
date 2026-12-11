// ===== Звуки уведомлений =====
// Файлы WAV в ресурсах (src/sounds, моно 22 кГц, 16 бит, пик -9 дБ - запас для громкости 200%).
// PlaySound громкость не меняет, поэтому играем через waveOut: отсчёты умножаются на 0..2,
// редкие пики выше 85% мягко прижимаются. Каждый звук в своём потоке, Windows смешивает их сама.
// Громкость у каждого типа своя (config.ini [sounds]), 0% - звук выключен. В «Не беспокоить» звуков нет.

enum { SN_KNOCK, SN_MESSAGE, SN_INVITE, SN_UPDATE, SN_COUNT };
static const int SN_RES[SN_COUNT] = {460, 461, 462, 463};
static const wchar_t* SN_KEY[SN_COUNT] = {L"knock", L"message", L"invite", L"update"};
struct SnData { const short* pcm = nullptr; size_t n = 0; int rate = 22050; bool tried = false; };
static SnData g_sn[SN_COUNT];

static bool snLoad(int k) {
    SnData& d = g_sn[k];
    if (d.tried) return d.pcm != nullptr;
    d.tried = true;
    HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(SN_RES[k]), MAKEINTRESOURCEW(10));  // RT_RCDATA
    if (!r) return false;
    HGLOBAL h = LoadResource(nullptr, r);
    const BYTE* p = h ? (const BYTE*)LockResource(h) : nullptr;
    DWORD sz = SizeofResource(nullptr, r);
    if (!p || sz < 44 || memcmp(p, "RIFF", 4) || memcmp(p + 8, "WAVE", 4)) return false;
    int ch = 0, bits = 0, rate = 0;
    for (DWORD o = 12; o + 8 <= sz;) {  // поиск блоков fmt и data
        DWORD len = *(const DWORD*)(p + o + 4);
        if (!memcmp(p + o, "fmt ", 4) && len >= 16) { ch = *(const WORD*)(p + o + 10); rate = *(const DWORD*)(p + o + 12); bits = *(const WORD*)(p + o + 22); }
        if (!memcmp(p + o, "data", 4)) {
            if (ch != 1 || bits != 16 || o + 8 + len > sz) return false;
            d.pcm = (const short*)(p + o + 8); d.n = len / 2; d.rate = rate;
            return true;
        }
        o += 8 + len + (len & 1);
    }
    return false;
}
struct SnJob { short* buf; size_t n; int rate; };
static DWORD WINAPI snThread(LPVOID arg) {
    SnJob* j = (SnJob*)arg;
    WAVEFORMATEX wf = {}; wf.wFormatTag = WAVE_FORMAT_PCM; wf.nChannels = 1; wf.nSamplesPerSec = j->rate; wf.wBitsPerSample = 16;
    wf.nBlockAlign = 2; wf.nAvgBytesPerSec = j->rate * 2;
    HANDLE ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    HWAVEOUT wo = nullptr;
    if (ev && waveOutOpen(&wo, WAVE_MAPPER, &wf, (DWORD_PTR)ev, 0, CALLBACK_EVENT) == MMSYSERR_NOERROR) {
        WAVEHDR hd = {}; hd.lpData = (LPSTR)j->buf; hd.dwBufferLength = (DWORD)(j->n * 2);
        if (waveOutPrepareHeader(wo, &hd, sizeof(hd)) == MMSYSERR_NOERROR) {
            if (waveOutWrite(wo, &hd, sizeof(hd)) == MMSYSERR_NOERROR) {
                DWORD limit = (DWORD)(j->n * 1000 / j->rate) + 3000;  // не ждать вечно, если устройство пропало
                ULONGLONG t0 = GetTickCount64();
                while (!(hd.dwFlags & WHDR_DONE) && GetTickCount64() - t0 < limit) WaitForSingleObject(ev, 200);
                if (!(hd.dwFlags & WHDR_DONE)) waveOutReset(wo);
            }
            waveOutUnprepareHeader(wo, &hd, sizeof(hd));
        }
        waveOutClose(wo);
    }
    if (ev) CloseHandle(ev);
    delete[] j->buf;
    delete j;
    return 0;
}
static void snPlay(int k, int volPct) {
    if (k < 0 || k >= SN_COUNT || volPct <= 0 || !snLoad(k)) return;
    const SnData& d = g_sn[k];
    float v = min(200, volPct) / 100.0f;
    SnJob* j = new SnJob{new short[d.n], d.n, d.rate};
    for (size_t i = 0; i < d.n; ++i) {
        float x = d.pcm[i] / 32768.0f * v, a = fabsf(x);
        if (a > 0.85f) a = 0.85f + 0.15f * tanhf((a - 0.85f) / 0.15f);  // мягкое ограничение пиков
        j->buf[i] = (short)(copysignf(a, x) * 32767.0f);
    }
    HANDLE t = CreateThread(nullptr, 0, snThread, j, 0, nullptr);
    if (t) CloseHandle(t); else { delete[] j->buf; delete j; }
}
static int g_nvol[SN_COUNT] = {100, 100, 100, 100};  // громкость каждого типа, %
static void nvolLoad() {
    for (int k = 0; k < SN_COUNT; ++k) {
        int v = GetPrivateProfileIntW(L"sounds", SN_KEY[k], 100, g_cfgPath);
        g_nvol[k] = v < 0 ? 0 : v > 200 ? 200 : v;
    }
}
static void nvolSave() {
    for (int k = 0; k < SN_COUNT; ++k) {
        wchar_t b[16]; swprintf(b, 16, L"%d", g_nvol[k]);
        WritePrivateProfileStringW(L"sounds", SN_KEY[k], b, g_cfgPath);
    }
}
static bool g_dnd;
static void nSound(int k) {  // звук события: с учётом громкости и «Не беспокоить»
    if (g_dnd) return;
    snPlay(k, g_nvol[k]);
}
