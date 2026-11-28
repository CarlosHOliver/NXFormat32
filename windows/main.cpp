// SPDX-License-Identifier: MIT
#include <windows.h>
#include <commctrl.h>
#include <dbt.h>
#include <shellapi.h>
#include <strsafe.h>
#include <thread>
#include <memory>
#include "storage.h"

namespace {
constexpr int comboId = 100, helpId = 101, formatId = 102, creditId = 103;
constexpr int cancelId = IDCANCEL, eraseId = 200, cluster32 = 132, cluster64 = 164;
constexpr UINT complete = WM_APP + 1;
constexpr wchar_t helpText[] =
    L"32 KiB é a opção padrão para uso geral no Nintendo Switch e o ponto de partida para cartões menores. "
    L"Clusters menores desperdiçam menos espaço com arquivos pequenos.\n\n"
    L"64 KiB pode fazer sentido em cartões grandes usados principalmente com arquivos grandes. "
    L"A compatibilidade pode variar. Experimente 32 KiB se o cartão não for reconhecido.\n\n"
    L"Ambas as opções mantêm o limite de 4 GiB menos 1 byte por arquivo. "
    L"A capacidade do cartão, por si só, não exige 64 KiB.";

HWND combo, button, status;
HFONT font;
UINT dpi = 96;
bool busy = false;
std::vector<Card> cards;

int px(int value) { return MulDiv(value, dpi, 96); }

std::wstring display(const Card& card) {
    wchar_t capacity[32]{};
    StringCchPrintfW(capacity, 32, L"%llu,%llu GB",
        static_cast<unsigned long long>(card.size / 1000000000),
        static_cast<unsigned long long>(card.size / 100000000 % 10));
    return std::wstring(1, card.letter) + L":\\  ·  " + card.name + L"  ·  " + capacity;
}

std::wstring windowsError(DWORD code) {
    wchar_t message[512]{};
    if (FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
            nullptr, code, 0, message, 512, nullptr))
        return message;
    return L"Erro do Windows " + std::to_wstring(code) + L".";
}

void refresh() {
    if (busy || SendMessageW(combo, CB_GETDROPPEDSTATE, 0, 0))
        return;
    std::vector<Card> found;
    bool failed = false;
    try { found = scan(); }
    catch (DWORD) { failed = true; }
    catch (const wchar_t*) { failed = true; }

    if (cards != found) {
        const auto previous = SendMessageW(combo, CB_GETCURSEL, 0, 0);
        SendMessageW(combo, CB_RESETCONTENT, 0, 0);
        for (size_t i = 0; i < found.size(); ++i) {
            const auto name = display(found[i]);
            SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name.c_str()));
            if (previous != CB_ERR && found[i] == cards[static_cast<size_t>(previous)])
                SendMessageW(combo, CB_SETCURSEL, i, 0);
        }
        if (found.size() == 1)
            SendMessageW(combo, CB_SETCURSEL, 0, 0);
        cards = std::move(found);
    }
    EnableWindow(button, SendMessageW(combo, CB_GETCURSEL, 0, 0) != CB_ERR);
    SetWindowTextW(status, failed ? L"Não foi possível consultar as unidades." :
        cards.empty() ? L"Insira um cartão SD compatível." : L"Selecione o cartão SD.");
}

int confirm(HWND window, const Card& card) {
    constexpr TASKDIALOG_BUTTON actions[]{{cancelId, L"Cancelar"}, {eraseId, L"Apagar e formatar"}};
    constexpr TASKDIALOG_BUTTON clusters[]{{cluster32, L"32 KiB (padrão)"}, {cluster64, L"64 KiB"}};
    const auto title = display(card);
    TASKDIALOGCONFIG dialog{};
    dialog.cbSize = sizeof dialog;
    dialog.hwndParent = window;
    dialog.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW;
    dialog.pszWindowTitle = L"Confirmar formatação";
    dialog.pszMainIcon = TD_WARNING_ICON;
    dialog.pszMainInstruction = title.c_str();
    dialog.pszContent = L"Todos os dados da partição serão apagados. A operação é irreversível. "
        L"Faça um backup antes de continuar.\n\nEscolha o tamanho de cluster do FAT32.";
    dialog.cButtons = ARRAYSIZE(actions);
    dialog.pButtons = actions;
    dialog.nDefaultButton = cancelId;
    dialog.cRadioButtons = ARRAYSIZE(clusters);
    dialog.pRadioButtons = clusters;
    dialog.nDefaultRadioButton = cluster32;
    int selected = 0, click = 0;
    if (FAILED(TaskDialogIndirect(&dialog, &click, &selected, nullptr)))
        throw L"Não foi possível abrir a confirmação.";
    return click == eraseId ? (selected == cluster64 ? 64 : 32) : 0;
}

void setBusy(bool value) {
    busy = value;
    EnableWindow(combo, !value);
    EnableWindow(button, !value && SendMessageW(combo, CB_GETCURSEL, 0, 0) != CB_ERR);
    if (value)
        SetWindowTextW(status, L"Formatando o cartão…");
}

void startFormat(HWND window) {
    if (busy)
        return;
    const auto selection = SendMessageW(combo, CB_GETCURSEL, 0, 0);
    if (selection == CB_ERR)
        return;
    const Card card = cards[static_cast<size_t>(selection)];
    try {
        if (!(inspect(card.letter, systemDisk()) == card))
            throw L"O cartão mudou ou foi removido.";
        Handle target(CreateFileW(card.volume.c_str(), GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_WRITE_THROUGH, nullptr));
        if (!target)
            throw GetLastError();
        sameExtent(target.value, card);
        KillTimer(window, 1);
        const int kib = confirm(window, card);
        if (kib != 0) {
            const auto layout = fat32::plan(card.size, card.sector, card.start, kib);
            setBusy(true);
            // Duplicate the exact handle before passing ownership to the worker.
            HANDLE duplicate = INVALID_HANDLE_VALUE;
            if (!DuplicateHandle(GetCurrentProcess(), target.value, GetCurrentProcess(), &duplicate,
                    0, FALSE, DUPLICATE_SAME_ACCESS))
                throw GetLastError();
            Handle pending(duplicate);
            std::thread([window, card, layout, duplicate] {
                auto message = std::make_unique<std::wstring>();
                {
                    Handle volume(duplicate);
                    try { formatCard(volume.value, card, layout); }
                    catch (DWORD code) { *message = windowsError(code); }
                    catch (const wchar_t* error) { *message = error; }
                    catch (...) { *message = L"Falha inesperada durante a formatação."; }
                }
                if (PostMessageW(window, complete, 0, reinterpret_cast<LPARAM>(message.get())))
                    message.release();
            }).detach();
            pending.value = INVALID_HANDLE_VALUE;
        }
    } catch (DWORD code) {
        setBusy(false);
        MessageBoxW(window, windowsError(code).c_str(), L"A formatação não foi concluída", MB_OK | MB_ICONERROR);
    } catch (const wchar_t* error) {
        setBusy(false);
        MessageBoxW(window, error, L"A formatação não foi concluída", MB_OK | MB_ICONERROR);
    } catch (...) {
        setBusy(false);
        MessageBoxW(window, L"Não foi possível iniciar a formatação.", L"NXFormat32", MB_OK | MB_ICONERROR);
    }
    if (!busy) {
        refresh();
        SetTimer(window, 1, 2000, nullptr);
    }
}

HWND child(HWND parent, const wchar_t* kind, const wchar_t* label, DWORD flags,
        int x, int y, int w, int h, int id = 0) {
    HWND control = CreateWindowExW(0, kind, label, WS_CHILD | WS_VISIBLE | flags,
        px(x), px(y), px(w), px(h), parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
        GetModuleHandleW(nullptr), nullptr);
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    return control;
}

void drawLogo(HDC dc) {
    RECT panel{px(18), px(18), px(133), px(133)};
    FillRect(dc, &panel, GetSysColorBrush(COLOR_BTNFACE));
    FrameRect(dc, &panel, GetSysColorBrush(COLOR_3DSHADOW));
    const POINT outline[]{{px(59), px(42)}, {px(101), px(42)}, {px(101), px(108)},
        {px(49), px(108)}, {px(49), px(52)}};
    HBRUSH cardBrush = CreateSolidBrush(RGB(15, 105, 112));
    auto previousBrush = SelectObject(dc, cardBrush);
    auto previousPen = SelectObject(dc, GetStockObject(NULL_PEN));
    Polygon(dc, outline, ARRAYSIZE(outline));
    SelectObject(dc, previousBrush);
    SelectObject(dc, previousPen);
    DeleteObject(cardBrush);
    for (int x = 61; x <= 89; x += 7) {
        RECT contact{px(x), px(53), px(x + 4), px(65)};
        FillRect(dc, &contact, GetSysColorBrush(COLOR_WINDOW));
    }
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    const auto previousFont = SelectObject(dc, font);
    RECT mark{px(49), px(77), px(101), px(101)};
    DrawTextW(dc, L"FAT32", -1, &mark, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(dc, previousFont);
}

LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_CREATE:
        font = CreateFontW(-px(16), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        combo = child(window, WC_COMBOBOXW, L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST,
            151, 18, 240, 180, comboId);
        child(window, WC_BUTTONW, L"[?]", WS_TABSTOP | BS_PUSHBUTTON, 402, 18, 50, 29, helpId);
        button = child(window, WC_BUTTONW, L"FORMATAR", WS_TABSTOP | BS_PUSHBUTTON,
            151, 61, 301, 49, formatId);
        status = child(window, WC_STATICW, L"Insira um cartão SD compatível.", SS_LEFT,
            151, 117, 301, 22);
        child(window, WC_LINK, L"<a id=\"profile\">Carlos Henrique · github.com/CarlosHOliver</a>",
            WS_TABSTOP, 18, 150, 440, 24, creditId);
        refresh();
        SetTimer(window, 1, 2000, nullptr);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        HDC dc = BeginPaint(window, &paint);
        drawLogo(dc);
        EndPaint(window, &paint);
        return 0;
    }
    case WM_TIMER:
    case WM_DEVICECHANGE:
        refresh();
        return 0;
    case WM_COMMAND:
        switch (LOWORD(wparam)) {
        case comboId:
            if (HIWORD(wparam) == CBN_SELCHANGE)
                EnableWindow(button, !busy && SendMessageW(combo, CB_GETCURSEL, 0, 0) != CB_ERR);
            return 0;
        case helpId:
            MessageBoxW(window, helpText, L"Ajuda · Tamanho do cluster", MB_OK | MB_ICONINFORMATION);
            return 0;
        case formatId:
            startFormat(window);
            return 0;
        }
        break;
    case WM_NOTIFY: {
        const auto* notification = reinterpret_cast<const NMHDR*>(lparam);
        if (notification->idFrom == creditId &&
            (notification->code == NM_CLICK || notification->code == NM_RETURN)) {
            ShellExecuteW(window, L"open", L"https://github.com/CarlosHOliver", nullptr, nullptr, SW_SHOWNORMAL);
            return 0;
        }
        break;
    }
    case complete: {
        std::unique_ptr<std::wstring> messageText(reinterpret_cast<std::wstring*>(lparam));
        setBusy(false);
        if (messageText->empty())
            MessageBoxW(window, L"Formatação concluída. O cartão está em FAT32.", L"NXFormat32",
                MB_OK | MB_ICONINFORMATION);
        else
            MessageBoxW(window, messageText->c_str(), L"A formatação não foi concluída", MB_OK | MB_ICONERROR);
        refresh();
        SetTimer(window, 1, 2000, nullptr);
        return 0;
    }
    case WM_CLOSE:
        if (busy)
            return 0;
        break;
    case WM_DESTROY:
        KillTimer(window, 1);
        DeleteObject(font);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

bool selfTest() {
    struct Fixture { uint64_t length; uint32_t sector; int kib; };
    constexpr Fixture fixtures[]{{8000000000ULL, 512, 32}, {64000000000ULL, 512, 32},
        {256000000000ULL, 512, 64}, {2000000000000ULL, 512, 64}, {1000000000000ULL, 4096, 64}};
    std::vector<uint8_t> buffer(fat32::bufferSize);
    for (const auto& fixture : fixtures) {
        const auto l = fat32::plan(fixture.length, fixture.sector, 1048576, fixture.kib);
        std::array<uint8_t, 512> backup{}, info{};
        bool boot = false, root = false;
        unsigned flushes = 0, fatCopies = 0;
        fat32::format(l, 1234, buffer.data(), [&](uint64_t pos, uint32_t count) {
            if (pos % l.sector || count % l.sector || pos + count > fixture.length)
                throw L"Escrita fora dos limites.";
            if (pos == 6 * l.sector && count == l.sector)
                std::copy_n(buffer.begin(), backup.size(), backup.begin());
            if (pos == l.sector && count == l.sector)
                std::copy_n(buffer.begin(), info.size(), info.begin());
            if (pos == 7 * l.sector && !std::equal(info.begin(), info.end(), buffer.begin()))
                throw L"Cópia do FSInfo inválida.";
            if ((pos == 32ULL * l.sector || pos == (32ULL + l.fat) * l.sector) && count == l.sector) {
                if (buffer[0] != 0xF8 || buffer[8] != 0xFF || buffer[11] != 0x0F)
                    throw L"Tabela FAT inválida.";
                ++fatCopies;
            }
            if (pos == static_cast<uint64_t>(l.firstData) * l.sector)
                root = buffer[11] == 8 && std::memcmp(buffer.data(), "SWITCH     ", 11) == 0;
            if (pos == 0 && count == l.sector)
                boot = flushes == 1 && buffer[510] == 0x55 && buffer[511] == 0xAA &&
                    buffer[13] * l.sector == static_cast<unsigned>(fixture.kib * 1024) &&
                    std::equal(backup.begin(), backup.end(), buffer.begin());
        }, [&] { ++flushes; });
        if (!boot || !root || flushes != 2 || fatCopies != 2 || l.clusters < 65525 ||
            static_cast<uint64_t>(l.fat) * l.sector / 4 < l.clusters + 2ULL)
            return false;
    }
    try { fat32::plan(1000000000, 512, 0, 64); }
    catch (const wchar_t*) { return true; }
    return false;
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR command, int show) {
    if (wcscmp(command, L"--self-test") == 0) {
        try { return selfTest() ? 0 : 1; }
        catch (...) { return 1; }
    }
    if (*command)
        return 1;

    SetProcessDPIAware();
    dpi = GetDpiForSystem();
    INITCOMMONCONTROLSEX controls{sizeof controls, ICC_STANDARD_CLASSES | ICC_LINK_CLASS};
    InitCommonControlsEx(&controls);
    WNDCLASSW kind{};
    kind.lpfnWndProc = windowProc;
    kind.hInstance = instance;
    kind.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    kind.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    kind.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    kind.lpszClassName = L"NXFormat32Main";
    if (!RegisterClassW(&kind))
        return 1;

    constexpr DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT bounds{0, 0, px(470), px(182)};
    AdjustWindowRectExForDpi(&bounds, style, FALSE, 0, dpi);
    HWND window = CreateWindowExW(0, kind.lpszClassName, L"NXFormat32", style,
        CW_USEDEFAULT, CW_USEDEFAULT, bounds.right - bounds.left, bounds.bottom - bounds.top,
        nullptr, nullptr, instance, nullptr);
    if (!window)
        return 1;
    ShowWindow(window, show);
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(window, &message)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    return static_cast<int>(message.wParam);
}
