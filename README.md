# NXFormat32

Formatador portátil de cartões microSD em FAT32 para o Nintendo Switch. O NXFormat32 detecta cartões compatíveis e formata a partição de dados existente, inclusive em cartões acima de 32 GB. Projeto de Carlos Henrique, distribuído sob a licença MIT.

## Downloads

Os arquivos da versão 1.0.0 serão publicados na página de releases após a aprovação do projeto. [GitHub Releases](https://github.com/CarlosHOliver/NXFormat32/releases)

| Sistema | Arquivo |
|---|---|
| Windows x64 | `NXFormat32-win-x64.exe` |
| Windows ARM64 | `NXFormat32-win-arm64.exe` |
| macOS Apple Silicon | `NXFormat32-osx-arm64.zip` |
| macOS Intel | `NXFormat32-osx-x64.zip` |

O Windows usa um único EXE. No macOS, extraia o ZIP para obter o `NXFormat32.app`. Cada versão inclui o runtime do .NET. Os arquivos da release incluem um manifesto SHA-256.

## Como usar

1. Faça backup de todo o conteúdo da partição do cartão.
2. No Windows, abra o EXE e aceite a solicitação de privilégios administrativos. No macOS, abra o aplicativo. A autorização de administrador será solicitada ao formatar.
3. Insira o microSD em um leitor SD ou USB. Confirme o volume e a capacidade exibidos. Caso o app liste mais de uma unidade, selecione o cartão.
4. Selecione **32 KiB** ou **64 KiB**. No macOS, essa escolha aparece depois de selecionar **FORMAT**. O botão **[?]** explica as duas opções.
5. Clique em **FORMAT** no Windows ou prossiga para a confirmação no macOS. Leia o aviso e confirme somente se o cartão exibido estiver correto. **Todos os dados da partição serão apagados. A operação é irreversível.**
6. Aguarde a conclusão e ejete o cartão pelo sistema operacional antes de removê-lo. Se o Windows mostrar informações antigas do sistema de arquivos, ejete e reinsira o cartão.

O volume formatado recebe o nome `SWITCH`. A formatação é rápida e recria as estruturas do sistema de arquivos. Ela não faz sanitização dos dados.

## 32 KiB ou 64 KiB?

- **32 KiB** é a configuração padrão do NXFormat32 para o Nintendo Switch original, Lite e OLED. É uma boa escolha para uso geral e reduz o espaço desperdiçado quando há muitos arquivos pequenos. Use também se o cartão ou algum utilitário apresentar problemas com 64 KiB.
- **64 KiB** é uma opção para cartões maiores que armazenam principalmente arquivos grandes. Pode aumentar o espaço desperdiçado com arquivos pequenos. A compatibilidade depende do dispositivo e dos utilitários que acessam o cartão. Capacidade alta, por si só, não exige 64 KiB.
- FAT32 limita cada arquivo a **4 GiB menos 1 byte** em ambos os modos. Partições pequenas demais para o número mínimo de clusters FAT32 são recusadas.

A Nintendo descreve as famílias de cartões aceitas no Switch original. O Switch 2 exige microSD Express para armazenamento de jogos. [FAQ de microSD da Nintendo](https://en-americas-support.nintendo.com/app/answers/detail/a_id/22481/~/microsd-card-faq)

## Requisitos e alcance

- Windows 11 de 64 bits com Windows PowerShell e o módulo Storage, ou macOS 14 ou posterior em Apple Silicon ou Intel. No Windows, a partição precisa ter uma letra de unidade.
- Cartão gravável com uma partição de dados FAT ou exFAT existente. O app preserva a tabela de partições e recusa cartões sem partição adequada ou com múltiplas partições de dados.
- Leitores USB só são aceitos quando o sistema identifica a mídia como removível. Alguns leitores apresentam o cartão como disco fixo e ficam fora da lista. Alguns pendrives removíveis também podem aparecer. Use o nome, a capacidade e o identificador exibidos para conferir o destino.
- Se a formatação falhar por uso da unidade, feche janelas e programas que acessam o cartão e tente de novo. Se ele não aparecer, verifique a trava do adaptador e se o sistema operacional reconhece a partição.
- Os builds do projeto não têm assinatura comercial do Windows nem notarização da Apple. A distribuição macOS usa assinatura local (ad hoc). O sistema pode pedir confirmação extra para abrir o aplicativo.

## Compilar e verificar

Instale o SDK do .NET 10 e execute na raiz do repositório.

```shell
dotnet build -c Release
dotnet run -c Release -- --self-test
dotnet publish -c Release -r win-x64 --self-contained true -p:PublishSingleFile=true -p:IncludeNativeLibrariesForSelfExtract=true -p:DebugType=None -o dist/win-x64
```

Substitua `win-x64` por `win-arm64`, `osx-arm64` ou `osx-x64` para produzir o binário de outra arquitetura. O workflow do GitHub Actions executa o teste de metadados FAT32, gera os pacotes macOS e prepara os quatro arquivos. A tag `v1.0.0` aciona a publicação da release.

O teste automatizado trabalha com metadados simulados e verifica setores lógicos de 512 e 4096 bytes, clusters de 32 e 64 KiB, cópias de segurança e limites de escrita. Para validar o fluxo físico antes de publicar, use um cartão descartável: cancele a primeira confirmação e verifique que os arquivos continuam presentes, formate um cartão acima de 32 GB e confirme o FAT32 e o tamanho de cluster após reinserir o cartão no leitor. Em seguida, verifique o reconhecimento no Switch. Repita no Windows e no macOS.

## Créditos e licença

Carlos Henrique. [GitHub de Carlos Henrique](https://github.com/CarlosHOliver)

Licença MIT. [Texto da licença](LICENSE)

Nintendo Switch é uma marca da Nintendo. NXFormat32 é um projeto independente.
