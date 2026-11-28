## NXFormat32 1.0.1

Esta versão substitui o executável Windows de cerca de 70 MB por um EXE nativo Win32 de menos de 256 KiB. O EXE é portátil e dispensa PowerShell e o .NET. A janela ficou mais compacta, com identificação do cartão, botão **[?]** e botão **FORMATAR**. Os pacotes macOS mantêm a implementação e incluem o runtime do .NET.

Projeto de Carlos Henrique ([CarlosHOliver](https://github.com/CarlosHOliver)), sob a licença MIT.

### O que está incluído

- Detecção automática de mídias removíveis compatíveis.
- Formatação rápida de uma partição FAT ou exFAT existente em FAT32, inclusive em cartões acima de 32 GB.
- Clusters de 32 KiB (padrão) e 64 KiB, com orientações no botão **[?]**.
- Confirmação de apagamento com nome, capacidade e identificador do destino.

### Downloads

| Sistema | Arquivo |
|---|---|
| Windows 11 x64 | [NXFormat32-win-x64.exe](https://github.com/CarlosHOliver/NXFormat32/releases/download/v1.0.1/NXFormat32-win-x64.exe) |
| Windows 11 ARM64 | [NXFormat32-win-arm64.exe](https://github.com/CarlosHOliver/NXFormat32/releases/download/v1.0.1/NXFormat32-win-arm64.exe) |
| macOS 14+ Apple Silicon | [NXFormat32-osx-arm64.zip](https://github.com/CarlosHOliver/NXFormat32/releases/download/v1.0.1/NXFormat32-osx-arm64.zip) |
| macOS 14+ Intel | [NXFormat32-osx-x64.zip](https://github.com/CarlosHOliver/NXFormat32/releases/download/v1.0.1/NXFormat32-osx-x64.zip) |

[SHA256SUMS.txt](https://github.com/CarlosHOliver/NXFormat32/releases/download/v1.0.1/SHA256SUMS.txt) contém os hashes dos quatro downloads.

### Uso rápido

1. Faça backup do microSD e insira-o em um leitor.
2. Execute o EXE no Windows ou extraia o ZIP e abra o NXFormat32.app no macOS.
3. Selecione o cartão, clique em **FORMATAR** no Windows ou **FORMAT** no macOS e confira o tamanho do cluster e a unidade no aviso.
4. Autorize e confirme somente se o destino estiver correto. **Todos os dados da partição serão apagados. A operação é irreversível.**
5. Aguarde a conclusão e ejete o cartão pelo sistema.

### Compatibilidade e validação

A versão preserva a tabela de partições e requer uma única partição de dados FAT ou exFAT. No Windows, a partição precisa ter uma letra. O FAT32 permite arquivos de até 4 GiB menos 1 byte. Os binários Windows são distribuídos sem assinatura comercial, e os aplicativos macOS recebem assinatura ad hoc, sem notarização.

Os testes automatizados exercitam as estruturas do FAT32 com volumes simulados de até 2 TB. A gravação física e o reconhecimento em um Switch ainda não foram validados.

[Instruções completas, requisitos e solução de problemas](https://github.com/CarlosHOliver/NXFormat32/blob/v1.0.1/README.md)
