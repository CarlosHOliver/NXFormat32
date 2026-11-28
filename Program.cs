using System.Diagnostics;
using System.Reflection;
using System.Text;
using System.Text.Json;

internal static class Program
{
    internal const string Credits = "Carlos Henrique · github.com/CarlosHOliver";
    internal const string Help = """
        32 KiB é a opção padrão para uso geral no Nintendo Switch e o ponto de partida para cartões menores. Clusters menores desperdiçam menos espaço quando há muitos arquivos pequenos.

        64 KiB pode fazer sentido em cartões grandes usados principalmente com arquivos grandes. Cada arquivo pequeno pode ocupar mais espaço e a compatibilidade varia entre dispositivos e ferramentas. Experimente 32 KiB se o cartão não for reconhecido.

        Os dois tamanhos mantêm o limite de 4 GiB menos 1 byte por arquivo do FAT32. A capacidade sozinha não obriga a escolher 64 KiB.
        """;

    internal static int Main(string[] args)
    {
        try
        {
            if (args is ["--self-test"])
            {
                SelfTest.Run();
                return 0;
            }

            if (args is ["--format", string token, string size] &&
                int.TryParse(size, out int cluster) && cluster is 32 or 64)
            {
                var card = JsonSerializer.Deserialize<Device>(Convert.FromBase64String(token)) ??
                    throw new IOException("Nenhum cartão selecionado.");
                if (OperatingSystem.IsWindows())
                    WindowsDisks.Format(card, cluster);
                else if (OperatingSystem.IsMacOS())
                    MacDisks.Format(card, cluster);
                else
                    return 1;
                return 0;
            }

            if (args.Length != 0)
                return 1;
            if (OperatingSystem.IsWindows())
                OpenWindows();
            else if (OperatingSystem.IsMacOS())
                OpenMac();
            else
                return 1;
            return 0;
        }
        catch (Exception error)
        {
            using var stderr = new StreamWriter(Console.OpenStandardError(), new UTF8Encoding(false));
            stderr.WriteLine(error.Message);
            return 1;
        }
    }

    private static string Executable => Environment.ProcessPath!;
    private static string? ManagedEntry => Path.GetFileNameWithoutExtension(Executable)
        .Equals("dotnet", StringComparison.OrdinalIgnoreCase) ? Path.Combine(AppContext.BaseDirectory, "NXFormat32.dll") : null;

    private static void OpenWindows()
    {
        using var resource = Assembly.GetExecutingAssembly().GetManifestResourceStream("NXFormat32.WindowsUI.ps1")!;
        using var reader = new StreamReader(resource);
        Environment.SetEnvironmentVariable("NXFORMAT_EXE", Executable);
        Environment.SetEnvironmentVariable("NXFORMAT_DLL", ManagedEntry);
        Environment.SetEnvironmentVariable("NXFORMAT_HELP", Help);
        Environment.SetEnvironmentVariable("NXFORMAT_CREDITS", Credits);
        try { WindowsDisks.RunScript(WindowsDisks.Discovery + "\n" + reader.ReadToEnd()); }
        catch (Exception error) { MessageBox(IntPtr.Zero, error.Message, "NXFormat32", 0x10); }
    }

    private static void OpenMac()
    {
        while (true)
        {
            Device[] cards = MacDisks.Scan().ToArray();
            string result = MacScript("""
                on run argv
                    set messageText to item 1 of argv
                    if item 2 of argv is "yes" then
                        set options to {"Sair", "[?]", "FORMAT"}
                    else
                        set options to {"Sair", "[?]"}
                    end if
                    set answer to display dialog messageText with title "NXFormat32" buttons options giving up after 3
                    if gave up of answer then return ""
                    return button returned of answer
                end run
                """, (cards.Length == 0 ? "Insira um cartão SD compatível." :
                    string.Join("\n", cards.Select(card => card.Display))) +
                    "\n\n" + Credits, cards.Length > 0 ? "yes" : "no");
            if (result == "Sair")
                return;
            if (result == "[?]")
            {
                Notify(Help);
                continue;
            }
            if (result != "FORMAT")
                continue;

            Device? selected = cards.Length == 1 ? cards[0] : ChooseCard(cards);
            if (selected is null)
                continue;

            string choice = MacScript("""
                on run argv
                    set answer to choose from list {"32 KiB", "64 KiB"} default items {"32 KiB"} ¬
                        with title "NXFormat32" with prompt (item 1 of argv) OK button name "Continuar" cancel button name "Cancelar"
                    if answer is false then return ""
                    return item 1 of answer
                end run
                """, selected.Display);
            if (choice is not ("32 KiB" or "64 KiB"))
                continue;
            int cluster = choice == "32 KiB" ? 32 : 64;
            string confirmation = MacScript("""
                on run argv
                    set answer to display dialog (item 1 of argv) with title "Confirmar formatação" ¬
                        buttons {"Cancelar", "Apagar e formatar"} default button "Cancelar" with icon caution
                    return button returned of answer
                end run
                """, $"{selected.Display}\nFAT32 · {cluster} KiB\n\nTodos os dados da partição serão apagados. " +
                    "A operação é irreversível. Faça um backup antes de continuar.");
            if (confirmation != "Apagar e formatar")
                continue;

            try
            {
                if (!MacDisks.Scan().Contains(selected))
                    throw new IOException("O cartão mudou ou foi removido.");
                string command = Quote(Executable);
                if (ManagedEntry is { } dll)
                    command += " " + Quote(dll);
                string token = Convert.ToBase64String(JsonSerializer.SerializeToUtf8Bytes(selected));
                MacScript("""
                    on run argv
                        do shell script (item 1 of argv) with administrator privileges
                    end run
                    """, $"{command} --format {Quote(token)} {cluster}");
                Notify("Formatação concluída. O cartão está em FAT32.");
            }
            catch (IOException error)
            {
                Notify("A formatação não foi concluída.\n\n" + error.Message);
            }
        }
    }

    private static Device? ChooseCard(Device[] cards)
    {
        string name = MacScript("""
            on run argv
                set answer to choose from list argv with title "NXFormat32" with prompt "Selecione o cartão"
                if answer is false then return ""
                return item 1 of answer
            end run
            """, cards.Select(card => card.Display).ToArray());
        return cards.SingleOrDefault(card => card.Display == name);
    }

    private static void Notify(string message) => MacScript("""
        on run argv
            display dialog (item 1 of argv) with title "NXFormat32" buttons {"OK"} default button "OK"
        end run
        """, message);

    private static string MacScript(string script, params string[] arguments) =>
        SystemCommand.Run("/usr/bin/osascript", ["-e", script, "--", .. arguments]).Trim();

    private static string Quote(string argument) => "'" + argument.Replace("'", "'\\''") + "'";

    [System.Runtime.InteropServices.DllImport("user32.dll", EntryPoint = "MessageBoxW",
        CharSet = System.Runtime.InteropServices.CharSet.Unicode)]
    private static extern int MessageBox(IntPtr window, string text, string caption, uint type);
}
