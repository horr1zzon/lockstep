// ===== Звуки уведомлений =====
// Файлы WAV в ресурсах (src/sounds, моно 22 кГц, 16 бит, пик -9 дБ - запас для громкости 200%).
// PlaySound громкость не меняет, поэтому играем через waveOut: отсчёты умножаются на 0..2,
// редкие пики выше 85% мягко прижимаются. Каждый звук в своём потоке, Windows смешивает их сама.
// Громкость у каждого типа своя (config.ini [sounds]), 0% - звук выключен. В «Не беспокоить» звуков нет.

enum { SN_KNOCK, SN_MESSAGE, SN_INVITE, SN_UPDATE, SN_AWARD, SN_COUNT, SN_ERROR = SN_COUNT, SN_ALL };  // SN_ERROR - свой звук ошибки (тройной тик), без ползунка
static const int SN_RES[SN_ALL] = {460, 461, 462, 463, 464, 465};
static const wchar_t* SN_KEY[SN_ALL] = {L"knock", L"message", L"invite", L"update", L"award", L"error"};
struct SnData { const short* pcm = nullptr; size_t n = 0; int rate = 22050; bool tried = false; };
static SnData g_sn[SN_ALL];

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
    if (k < 0 || k >= SN_ALL || volPct <= 0 || !snLoad(k)) return;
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

// «Послушать» в настройках: один звук за раз, повторное нажатие - сначала, громкость меняется прямо во время звучания.
// Звук идёт кусками по 40 мс (3 в очереди), каждый кусок умножается на текущую громкость - отставание около 0,1 с.
static volatile LONG g_prevGen = 0, g_prevVol = 100, g_prevKind = -1;
static float snScale(short s, float v) {
    float x = s / 32768.0f * v, a = fabsf(x);
    if (a > 0.85f) a = 0.85f + 0.15f * tanhf((a - 0.85f) / 0.15f);
    return copysignf(a, x) * 32767.0f;
}
struct SnPrevJob { int k; LONG gen; };
static DWORD WINAPI snPrevThread(LPVOID arg) {
    SnPrevJob job = *(SnPrevJob*)arg; delete (SnPrevJob*)arg;
    const SnData& d = g_sn[job.k];
    WAVEFORMATEX wf = {}; wf.wFormatTag = WAVE_FORMAT_PCM; wf.nChannels = 1; wf.nSamplesPerSec = d.rate; wf.wBitsPerSample = 16;
    wf.nBlockAlign = 2; wf.nAvgBytesPerSec = d.rate * 2;
    HANDLE ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    HWAVEOUT wo = nullptr;
    if (!ev || waveOutOpen(&wo, WAVE_MAPPER, &wf, (DWORD_PTR)ev, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) { if (ev) CloseHandle(ev); return 0; }
    const size_t CH = (size_t)d.rate / 25;  // 40 мс
    static const int NB = 3;
    std::vector<short> buf[NB];
    WAVEHDR hd[NB] = {};
    size_t pos = 0;
    bool busy[NB] = {};
    auto fill = [&](int i) -> bool {
        if (pos >= d.n) return false;
        size_t n = min(CH, d.n - pos);
        buf[i].resize(n);
        LONG pv = g_prevVol; float v = (pv < 0 ? 0 : pv > 200 ? 200 : pv) / 100.0f;
        for (size_t j = 0; j < n; ++j) buf[i][j] = (short)snScale(d.pcm[pos + j], v);
        pos += n;
        hd[i] = {}; hd[i].lpData = (LPSTR)buf[i].data(); hd[i].dwBufferLength = (DWORD)(n * 2);
        if (waveOutPrepareHeader(wo, &hd[i], sizeof(WAVEHDR)) != MMSYSERR_NOERROR) return false;
        if (waveOutWrite(wo, &hd[i], sizeof(WAVEHDR)) != MMSYSERR_NOERROR) { waveOutUnprepareHeader(wo, &hd[i], sizeof(WAVEHDR)); return false; }
        busy[i] = true;
        return true;
    };
    for (int i = 0; i < NB; ++i) fill(i);
    ULONGLONG t0 = GetTickCount64(), limit = d.n * 1000 / d.rate + 3000;
    while (GetTickCount64() - t0 < limit) {
        if (g_prevGen != job.gen) { waveOutReset(wo); break; }  // нажали «Послушать» ещё раз или закрыли настройки
        bool any = false;
        for (int i = 0; i < NB; ++i) {
            if (busy[i] && (hd[i].dwFlags & WHDR_DONE)) { waveOutUnprepareHeader(wo, &hd[i], sizeof(WAVEHDR)); busy[i] = false; fill(i); }
            any = any || busy[i];
        }
        if (!any) break;
        WaitForSingleObject(ev, 20);
    }
    for (int i = 0; i < NB; ++i) if (busy[i]) { waveOutReset(wo); break; }
    for (int i = 0; i < NB; ++i) if (busy[i]) waveOutUnprepareHeader(wo, &hd[i], sizeof(WAVEHDR));
    waveOutClose(wo);
    CloseHandle(ev);
    if (g_prevGen == job.gen) InterlockedExchange(&g_prevKind, -1);
    return 0;
}
static void snPreview(int k, int volPct) {  // прежний звук «Послушать» обрывается, новый - с начала
    LONG gen = InterlockedIncrement(&g_prevGen);
    if (k < 0 || k >= SN_ALL || !snLoad(k)) return;
    InterlockedExchange(&g_prevVol, volPct);
    InterlockedExchange(&g_prevKind, k);
    HANDLE t = CreateThread(nullptr, 0, snPrevThread, new SnPrevJob{k, gen}, 0, nullptr);
    if (t) CloseHandle(t);
}
static void snPreviewVol(int k, int volPct) { if (g_prevKind == k) InterlockedExchange(&g_prevVol, volPct); }  // ползунок - сразу в звук
static void snPreviewStop() { InterlockedIncrement(&g_prevGen); }

static int g_nvol[SN_COUNT] = {40, 40, 40, 40, 40};  // громкость каждого типа, % (по умолчанию 40 - с 2.9.1)
static void nvolSave();
static void nvolLoad() {
    // 2.9.1 (14.12, решение пользователя): громкость по умолчанию 40%. У обновившихся 100% (прежнее «по умолчанию») -
    // тоже 40, один раз ([sounds] v=2); кто ставил своё (не 100) - не трогаем
    bool mig = GetPrivateProfileIntW(L"sounds", L"v", 0, g_cfgPath) < 2;
    for (int k = 0; k < SN_COUNT; ++k) {
        int v = GetPrivateProfileIntW(L"sounds", SN_KEY[k], 40, g_cfgPath);
        if (mig && v == 100) v = 40;
        g_nvol[k] = v < 0 ? 0 : v > 200 ? 200 : v;
    }
    if (mig) { nvolSave(); WritePrivateProfileStringW(L"sounds", L"v", L"2", g_cfgPath); }
}
static void nvolSave() {
    for (int k = 0; k < SN_COUNT; ++k) {
        wchar_t b[16]; swprintf(b, 16, L"%d", g_nvol[k]);
        WritePrivateProfileStringW(L"sounds", SN_KEY[k], b, g_cfgPath);
    }
}
// Звуки уведомлений - один голос (15.12, решение пользователя): новый звук не накладывается на прежний,
// прежний гаснет за 70 мс, новый начинается сразу. Одно устройство waveOut, свой поток, куски по 20 мс (4 в очереди).
struct SnVoice { int k; size_t pos; float vol; int fade; };  // fade: -1 - звучит, иначе сколько отсчётов затухания осталось
static SRWLOCK g_snvLk = SRWLOCK_INIT;
static std::vector<SnVoice> g_snv;
static bool g_snvRun = false;
static const int SNV_RATE = 22050, SNV_FADE = SNV_RATE * 70 / 1000, SNV_CH = SNV_RATE / 50;
static DWORD WINAPI snvThread(LPVOID) {
    WAVEFORMATEX wf = {}; wf.wFormatTag = WAVE_FORMAT_PCM; wf.nChannels = 1; wf.nSamplesPerSec = SNV_RATE; wf.wBitsPerSample = 16;
    wf.nBlockAlign = 2; wf.nAvgBytesPerSec = SNV_RATE * 2;
    HANDLE ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    HWAVEOUT wo = nullptr;
    if (!ev || waveOutOpen(&wo, WAVE_MAPPER, &wf, (DWORD_PTR)ev, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
        if (ev) CloseHandle(ev);
        AcquireSRWLockExclusive(&g_snvLk); g_snv.clear(); g_snvRun = false; ReleaseSRWLockExclusive(&g_snvLk);
        return 0;
    }
    static const int NB = 4;
    std::vector<short> buf[NB];
    WAVEHDR hd[NB] = {};
    bool busy[NB] = {};
    std::vector<float> mix(SNV_CH);
    auto fill = [&](int i) -> bool {  // false - голосов нет
        AcquireSRWLockExclusive(&g_snvLk);
        if (g_snv.empty()) { ReleaseSRWLockExclusive(&g_snvLk); return false; }
        std::fill(mix.begin(), mix.end(), 0.0f);
        for (auto& v : g_snv) {
            const SnData& d = g_sn[v.k];
            for (int j = 0; j < SNV_CH && v.pos < d.n && v.fade != 0; ++j, ++v.pos) {
                float g = v.fade < 0 ? 1.0f : (float)v.fade / SNV_FADE;
                if (v.fade > 0) --v.fade;
                mix[j] += d.pcm[v.pos] / 32768.0f * v.vol * g;
            }
        }
        g_snv.erase(std::remove_if(g_snv.begin(), g_snv.end(), [](const SnVoice& v) { return v.fade == 0 || v.pos >= g_sn[v.k].n; }), g_snv.end());
        ReleaseSRWLockExclusive(&g_snvLk);
        buf[i].resize(SNV_CH);
        for (int j = 0; j < SNV_CH; ++j) {
            float x = mix[j], a = fabsf(x);
            if (a > 0.85f) a = 0.85f + 0.15f * tanhf((a - 0.85f) / 0.15f);
            buf[i][j] = (short)(copysignf(min(a, 1.0f), x) * 32767.0f);
        }
        hd[i] = {}; hd[i].lpData = (LPSTR)buf[i].data(); hd[i].dwBufferLength = SNV_CH * 2;
        if (waveOutPrepareHeader(wo, &hd[i], sizeof(WAVEHDR)) != MMSYSERR_NOERROR) return false;
        if (waveOutWrite(wo, &hd[i], sizeof(WAVEHDR)) != MMSYSERR_NOERROR) { waveOutUnprepareHeader(wo, &hd[i], sizeof(WAVEHDR)); return false; }
        busy[i] = true;
        return true;
    };
    for (int i = 0; i < NB; ++i) fill(i);
    ULONGLONG lastDone = GetTickCount64();
    for (;;) {
        bool any = false;
        for (int i = 0; i < NB; ++i) {
            if (busy[i] && (hd[i].dwFlags & WHDR_DONE)) { waveOutUnprepareHeader(wo, &hd[i], sizeof(WAVEHDR)); busy[i] = false; lastDone = GetTickCount64(); fill(i); }
            if (!busy[i] && fill(i)) lastDone = GetTickCount64();
            any = any || busy[i];
        }
        if (!any) {  // всё доиграло: выходим, если новых голосов не появилось
            AcquireSRWLockExclusive(&g_snvLk);
            bool empty = g_snv.empty();
            if (empty) g_snvRun = false;
            ReleaseSRWLockExclusive(&g_snvLk);
            if (empty) break;
            continue;
        }
        if (GetTickCount64() - lastDone > 3000) {  // устройство пропало - не висеть
            waveOutReset(wo);
            AcquireSRWLockExclusive(&g_snvLk); g_snv.clear(); g_snvRun = false; ReleaseSRWLockExclusive(&g_snvLk);
            break;
        }
        WaitForSingleObject(ev, 10);
    }
    for (int i = 0; i < NB; ++i) if (busy[i]) { waveOutReset(wo); break; }
    for (int i = 0; i < NB; ++i) if (busy[i]) waveOutUnprepareHeader(wo, &hd[i], sizeof(WAVEHDR));
    waveOutClose(wo);
    CloseHandle(ev);
    return 0;
}
static void snVoice(int k, int volPct) {
    if (k < 0 || k >= SN_ALL || volPct <= 0 || !snLoad(k)) return;
    if (g_sn[k].rate != SNV_RATE) { snPlay(k, volPct); return; }
    AcquireSRWLockExclusive(&g_snvLk);
    for (auto& v : g_snv) if (v.fade < 0) v.fade = SNV_FADE;  // прежний - гаснет
    g_snv.push_back({k, 0, min(200, volPct) / 100.0f, -1});
    bool start = !g_snvRun;
    g_snvRun = true;
    ReleaseSRWLockExclusive(&g_snvLk);
    if (start) {
        HANDLE t = CreateThread(nullptr, 0, snvThread, nullptr, 0, nullptr);
        if (t) CloseHandle(t);
        else { AcquireSRWLockExclusive(&g_snvLk); g_snv.clear(); g_snvRun = false; ReleaseSRWLockExclusive(&g_snvLk); }
    }
}
static bool g_dnd;
static void nSound(int k) {  // звук события: с учётом громкости и «Не беспокоить»
    if (g_dnd) return;
    snVoice(k, g_nvol[k]);
}
