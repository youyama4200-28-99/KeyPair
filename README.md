# KeyPair

Windows 11 で日本語配列（JIS）と英語配列（US）のキーボードを同時に使うためのツールです。設定したいキーボードの **P** を押して入力元を特定し、その機器の配列を指定します。入力言語を切り替える必要はありません。

**[最新版の KeyPair.exe をダウンロード](https://github.com/youyama4200-28-99/KeyPair/releases/latest/download/KeyPair.exe)**　·　[リリースと SHA-256](https://github.com/youyama4200-28-99/KeyPair/releases)　·　[MIT License](LICENSE)

Windows 11 x64 / .NET Framework 4.8 以降 / 日本語 UI。EXE 単体で動作し、インストールや常駐は不要です。実行ファイルは未署名です。設定の書き込みには管理者権限を使います。

![KeyPair の初期画面。対象のキーボードを選択し、JIS、US、AUTO のいずれかを指定します。](docs/initial.png)

## 最初に確認すること

1. Windows の「設定」→「時刻と言語」→「言語と地域」→「日本語」の「…」→「言語のオプション」を開きます。
2. キーボードのレイアウトが固定されている場合は「レイアウトを変更する」で「接続済みキーボード レイアウトを使用する」を選び、保存して Windows を再起動します。この全体設定を KeyPair が変更することはありません。
3. メモ帳で日本語 IME を英数（A）にし、各キーボードで Shift＋2 を押します。両方のキーを離して P の右隣を押します。次の表と一致する機器はそのまま使えます。

| 配列 | Shift＋2 | P の右隣 |
| --- | --- | --- |
| JIS | `"` | `@` |
| US | `@` | `[` |

### 2 台まで入力結果を比べる

[キーボード配列の確認ページ](docs/layout-check.html)を GitHub で開き、ファイル欄の「Download raw file（生ファイルをダウンロード）」から `layout-check.html` を保存します。保存したファイルをブラウザーで開くと、オフラインで使えます。EXE の起動や管理者権限は不要です。

上の手順でメモ帳に出た記号を、希望配列と一緒にキーボードごとに選びます。配列を変える前や、同じ接続先につなぎ直した後の再確認に使えます。ページは選んだ記号を比較するだけで、キー入力の取得や Windows の設定変更は行いません。

## 配列を変える

1. `KeyPair.exe` を起動して「キーを押して選択」をクリックし、画面を手前にしたまま、設定したいキーボードの **P** を1回押します。
2. 製品名、接続先、デバイス インスタンス パスを確認します。同名のキーボードが複数ある場合も、実際に入力した機器を選択できます。
3. **JIS**、**US**、**AUTO** のいずれかを選び、「変更を確認する」を押します。対象と変更内容を確認し、管理者確認後の最終画面で「はい」を押すと保存されます。
4. 対象を同じ USB ポートにつなぎ直し、メモ帳で再確認します。無線レシーバーを抜くと、共用しているマウスなども一時的に切断されます。

**AUTO は個別指定の解除です。** キートップの刻印を判定する機能はありません。表示される「個別設定」は Windows に保存した指定です。反映後の入力は実際にキーを押して確認してください。

USB ポート、ハブ、接続方式が変わると Windows が別の入力元として登録することがあります。新しい接続先で刻印と入力がずれた場合だけ、そこでもう一度指定してください。

## 変更の取り消し

同じ入力元を選択し、「前の設定に戻す」から確認して再接続します。復元できるのは、このアプリが同じユーザー・同じ入力元で最後に変更した1回分です。現在値と履歴が一致しない場合は復元を無効にします。EXE を削除しても Windows の配列指定は残ります。個別指定を残したくない場合は先に AUTO を適用してください。

## 仕組みと制限

- Windows の [Raw Input](https://learn.microsoft.com/en-us/windows/win32/inputdev/about-raw-input) を使い、選択中の最長30秒間、前面で受け取った入力のヘッダーから機器を特定します。押した文字の記録や外部送信は行いません。
- 対象は Windows 標準の `kbdhid` で動作する、接続中の HID キーボードです。PS/2 やリモート入力には対応しません。複数の物理キーボードが同じ論理入力元を共有する場合、個別には指定できません。
- 変更対象は `HKEY_LOCAL_MACHINE\SYSTEM\CurrentControlSet\Enum\<デバイス インスタンス パス>\Device Parameters` の次の2値だけです。PC のほかのユーザーにも影響します。既存の組み合わせが表にない場合や対象が特定できない場合は書き込みません。

| モード | KeyboardTypeOverride | KeyboardSubtypeOverride |
| --- | --- | --- |
| JIS | DWORD 7 | DWORD 2 |
| US | DWORD 4 | DWORD 0 |
| AUTO | 値なし | 値なし |

- 復元用に、入力元 ID のハッシュと変更前後のモードを `%LOCALAPPDATA%\KeyPairLayout` に保存します。
- 個別指定の動作は機器や環境に依存します。参考資料は [Microsoft の機器識別子の解説](https://learn.microsoft.com/en-us/windows-hardware/drivers/install/instance-ids)、[外付け JIS と US の併用例](https://note.com/ikarga/n/n6ed4df6f5709)、[Windows のレイアウト設定の検証](https://zenn.dev/appletllc/articles/66cbac49e0f7b9) です。

## ビルドとテスト

Windows 11 x64 の PowerShell でリポジトリのルートから実行します。.NET Framework 同梱の C# コンパイラと WPF を使います。

```powershell
.\Build.ps1
.\Build.ps1 -Test
```

通常のビルドは `KeyPair.exe` を生成します。`-Test` は接続機器を読み取り、メモリ上のテストデータで設定変更、復元、書き込み失敗時の処理を検証します。実機のレジストリは変更しません。テスト出力や生成された画面画像には機器の識別情報が含まれることがあります。共有前に確認してください。

確認ページの開発者向けテストは Python 3 と Playwright を使い、HTML 本体を Chromium のテストページにオフラインで読み込みます。ページを利用するだけなら、この手順は不要です。

```sh
python -m pip install playwright
python -m playwright install chromium
python tests/layout_check.py
```

## ライセンス

KeyPair のソースコードと配布版は [MIT License](LICENSE) で公開しています。個人・商用を問わず、利用、改変、再配布ができます。ソフトウェアの複製物または重要な部分を配布する際は、著作権表示と許諾文を含めてください。配布物に `LICENSE` を同梱すると簡単です。
