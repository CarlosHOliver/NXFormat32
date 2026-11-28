# NXFormat32

Formatador portátil de cartões microSD em FAT32 para o Nintendo Switch. O NXFormat32 detecta cartões compatíveis e formata a partição de dados existente, inclusive em cartões acima de 32 GB. Projeto de Carlos Henrique, distribuído sob a licença MIT.

## Downloads

Baixe o arquivo da versão **1.0.1** que corresponde ao seu sistema. [Notas da versão e todos os downloads](https://github.com/CarlosHOliver/NXFormat32/releases/tag/v1.0.1)

| Sistema | Arquivo |
|---|---|
| Windows x64 | [Baixar NXFormat32-win-x64.exe](https://github.com/CarlosHOliver/NXFormat32/releases/download/v1.0.1/NXFormat32-win-x64.exe) |
| Windows ARM64 | [Baixar NXFormat32-win-arm64.exe](https://github.com/CarlosHOliver/NXFormat32/releases/download/v1.0.1/NXFormat32-win-arm64.exe) |
| macOS Apple Silicon | [Baixar NXFormat32-osx-arm64.zip](https://github.com/CarlosHOliver/NXFormat32/releases/download/v1.0.1/NXFormat32-osx-arm64.zip) |
| macOS Intel | [Baixar NXFormat32-osx-x64.zip](https://github.com/CarlosHOliver/NXFormat32/releases/download/v1.0.1/NXFormat32-osx-x64.zip) |

O Windows usa um único EXE. No macOS, extraia o ZIP para obter o `NXFormat32.app`. O executável do Windows é nativo e usa apenas componentes do sistema. O pacote do macOS inclui o runtime do .NET. No Windows, confira a arquitetura em **Configurações > Sistema > Sobre > Tipo de sistema**. No Mac, consulte **menu Apple > Sobre Este Mac** e verifique o chip ou processador.

### Verificar o download

Compare o SHA-256 calculado com a linha do mesmo arquivo no [SHA256SUMS.txt](https://github.com/CarlosHOliver/NXFormat32/releases/download/v1.0.1/SHA256SUMS.txt).

```powershell
Get-FileHash .\NXFormat32-win-x64.exe -Algorithm SHA256
```

```sh
shasum -a 256 NXFormat32-osx-arm64.zip
```

## Como usar

1. Faça backup de todo o conteúdo da partição do cartão.
2. No Windows, abra o EXE e aceite a solicitação de privilégios administrativos. No macOS, abra o aplicativo. A autorização de administrador será solicitada ao formatar.
3. Insira o microSD em um leitor SD ou USB. Confirme o volume e a capacidade exibidos. Caso o app liste mais de uma unidade, selecione o cartão.
4. Clique em **FORMATAR** no Windows ou **FORMAT** no macOS e selecione **32 KiB** ou **64 KiB**. O botão **[?]** na janela principal explica as duas opções.
5. Leia o aviso e confirme somente se o cartão exibido estiver correto. **Todos os dados da partição serão apagados. A operação é irreversível.**
6. Aguarde a conclusão e ejete o cartão pelo sistema operacional antes de removê-lo. Se o Windows mostrar informações antigas do sistema de arquivos, ejete e reinsira o cartão.

O volume formatado recebe o nome `SWITCH`. A formatação é rápida e recria as estruturas do sistema de arquivos. Ela não faz sanitização dos dados.

## 32 KiB ou 64 KiB?

- **32 KiB** é a configuração padrão do NXFormat32 para o Nintendo Switch original, Lite e OLED. É uma boa escolha para uso geral e reduz o espaço desperdiçado quando há muitos arquivos pequenos. Use também se o cartão ou algum utilitário apresentar problemas com 64 KiB.
- **64 KiB** é uma opção para cartões maiores que armazenam principalmente arquivos grandes. Pode aumentar o espaço desperdiçado com arquivos pequenos. A compatibilidade depende do dispositivo e dos utilitários que acessam o cartão. Capacidade alta, por si só, não exige 64 KiB.
- FAT32 limita cada arquivo a **4 GiB menos 1 byte** em ambos os modos. Partições pequenas demais para o número mínimo de clusters FAT32 são recusadas.

A Nintendo descreve as famílias de cartões aceitas no Switch original. O Switch 2 exige microSD Express para armazenamento de jogos. [FAQ de microSD da Nintendo](https://en-americas-support.nintendo.com/app/answers/detail/a_id/22481/~/microsd-card-faq)

## Requisitos e alcance

- Windows 11 de 64 bits, ou macOS 14 ou posterior em Apple Silicon ou Intel. No Windows, a partição precisa ter uma letra de unidade.
- Cartão gravável com uma partição de dados FAT ou exFAT existente. O app preserva a tabela de partições e recusa cartões sem partição adequada ou com múltiplas partições de dados.
- Leitores USB só são aceitos quando o sistema identifica a mídia como removível. Alguns leitores apresentam o cartão como disco fixo e ficam fora da lista. Alguns pendrives removíveis também podem aparecer. Use o nome, a capacidade e o identificador exibidos para conferir o destino.
- Se a formatação falhar por uso da unidade, feche janelas e programas que acessam o cartão e tente de novo. Se ele não aparecer, verifique a trava do adaptador e se o sistema operacional reconhece a partição.
- Os builds do projeto não têm assinatura comercial do Windows nem notarização da Apple. A distribuição macOS usa assinatura local (ad hoc). O sistema pode pedir confirmação extra para abrir o aplicativo.

## Solução de problemas

| Sintoma | O que conferir |
|---|---|
| O cartão não aparece | Confira se o sistema monta o cartão, se a trava do adaptador está liberada e se existe uma única partição de dados FAT ou exFAT. No Windows, confira a letra da unidade. |
| O cartão aparece, mas o app não consegue formatar | Feche o Explorador ou Finder e os outros programas que estejam usando a unidade. Verifique se a autorização administrativa foi concedida. |
| O Switch não reconhece o cartão | Confirme o FAT32 no computador e verifique se o cartão é compatível com o modelo do Switch. Se foi usado 64 KiB, faça backup antes de tentar novamente com 32 KiB. O app preserva a tabela de partições existente. |
| O macOS bloqueia a abertura | Se você conferiu a origem e o SHA-256 do arquivo, procure o aviso do NXFormat32 em **Ajustes do Sistema > Privacidade e Segurança**. A opção para abrir depende das políticas do Mac. |

## Compilar e verificar

### Windows

Instale o Visual Studio Build Tools com a carga **Desenvolvimento para desktop com C++** e o Windows SDK. Para ARM64, inclua as ferramentas C++ ARM64. Execute na raiz do projeto.

```powershell
.\windows\build.cmd x64
.\windows\build.cmd arm64
.\windows\build.cmd x64 test
(Start-Process dist/native-x64-test/NXFormat32.exe -ArgumentList '--self-test' -Wait -PassThru).ExitCode
```

Os executáveis ficam em `dist/native-x64` e `dist/native-arm64`. O teste usa dados simulados e retorna zero quando passa.

### macOS

Instale o SDK do .NET 10 e execute na raiz do projeto.

```sh
dotnet run -c Release -- --self-test
dotnet publish -c Release -r osx-arm64 --self-contained true -p:PublishSingleFile=true -p:IncludeNativeLibrariesForSelfExtract=true -p:DebugType=None -o dist/osx-arm64
```

Para Intel, substitua `osx-arm64` por `osx-x64`. O GitHub Actions executa os testes, empacota os apps macOS e publica os quatro downloads a partir da tag `v1.0.1`.

O teste automatizado trabalha com metadados simulados e verifica setores lógicos de 512 e 4096 bytes, clusters de 32 e 64 KiB, cópias de segurança e limites de escrita. Para testar o fluxo físico, use um cartão descartável: cancele a primeira confirmação e verifique que os arquivos continuam presentes, formate um cartão acima de 32 GB e confirme o FAT32 e o tamanho de cluster após reinserir o cartão no leitor. Em seguida, verifique o reconhecimento no Switch. Repita no Windows e no macOS.

## Créditos e licença

Carlos Henrique. [GitHub de Carlos Henrique](https://github.com/CarlosHOliver)

Licença MIT. [Texto da licença](LICENSE)

Nintendo Switch é uma marca da Nintendo. NXFormat32 é um projeto independente.
