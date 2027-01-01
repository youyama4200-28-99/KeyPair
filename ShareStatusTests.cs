using System;

namespace KeyPair {
internal static class ShareStatusTests {
    static int count;

    static void Check(string name,string actual,string windows,string saved,string pending,string restore) {
        string expected=string.Join("\n",new[]{
            "Windows 側の判定　"+windows,
            "保存済みの個別設定　"+saved,
            "未保存の変更　"+pending,
            "前の設定に戻す　"+restore,
            "",
            "このアプリの画面上の状態です。保存した指定と実際の入力結果は異なる場合があります。"
        });
        // A complete allowlist also rejects extra lines or raw values in the share text.
        if(!string.Equals(actual,expected,StringComparison.Ordinal))throw new Exception(name+"\n"+actual);
        count++;
    }

    public static int Main() {
        const string enabled="接続機器ごとの配列が有効", blocked="Windows の設定を確認";
        const string same="なし（保存済みと同じ）", empty="未選択", auto="AUTO（個別指定なし）";
        const string allowed="利用可", unavailable="利用不可", unsupported="未対応";

        Check("startup",ShareStatus.Format(true,false,false,Mode.Other,Mode.Other,false),enabled,"機器未選択",empty,unavailable);
        Check("no selection ignores stale state",ShareStatus.Format(false,false,true,Mode.Jis,Mode.Us,true),blocked,"機器未選択",empty,unavailable);

        Check("saved JIS",ShareStatus.Format(true,true,true,Mode.Jis,Mode.Jis,false),enabled,"JIS",same,unavailable);
        Check("saved US",ShareStatus.Format(true,true,true,Mode.Us,Mode.Us,true),enabled,"US",same,allowed);
        Check("saved AUTO with Windows check",ShareStatus.Format(false,true,true,Mode.Default,Mode.Default,false),blocked,auto,same,unavailable);
        Check("pending JIS to US",ShareStatus.Format(true,true,true,Mode.Jis,Mode.Us,true),enabled,"JIS","US",allowed);
        Check("pending JIS to AUTO",ShareStatus.Format(true,true,true,Mode.Jis,Mode.Default,false),enabled,"JIS",auto,unavailable);
        Check("pending US to JIS",ShareStatus.Format(true,true,true,Mode.Us,Mode.Jis,true),enabled,"US","JIS",allowed);
        Check("pending US to AUTO",ShareStatus.Format(true,true,true,Mode.Us,Mode.Default,false),enabled,"US",auto,unavailable);
        Check("pending AUTO to JIS",ShareStatus.Format(true,true,true,Mode.Default,Mode.Jis,false),enabled,auto,"JIS",unavailable);
        Check("pending AUTO to US",ShareStatus.Format(true,true,true,Mode.Default,Mode.Us,true),enabled,auto,"US",allowed);
        Check("no pending selection",ShareStatus.Format(true,true,true,Mode.Jis,Mode.Other,false),enabled,"JIS",empty,unavailable);

        Check("unsupported pair",ShareStatus.Format(true,true,true,Mode.Other,Mode.Other,false),enabled,unsupported,empty,unavailable);
        Check("read failure",ShareStatus.Format(true,true,false,Mode.Other,Mode.Other,false),enabled,"確認不可",empty,unavailable);
        Mode unknown=(Mode)900123;
        Check("unsupported persisted or pending number",ShareStatus.Format(true,true,true,unknown,unknown,false),enabled,unsupported,unsupported,unavailable);
        Check("unsupported pending number",ShareStatus.Format(true,true,true,Mode.Jis,unknown,true),enabled,"JIS",unsupported,allowed);
        Check("ignore stale actions after read failure",ShareStatus.Format(true,true,false,Mode.Jis,Mode.Us,true),enabled,"確認不可","確認不可",unavailable);
        Check("ignore stale actions with unsupported pair",ShareStatus.Format(true,true,true,Mode.Other,Mode.Us,true),enabled,unsupported,unsupported,unavailable);
        Check("ignore stale actions with unknown number",ShareStatus.Format(true,true,true,unknown,Mode.Jis,true),enabled,unsupported,unsupported,unavailable);
        Check("ignore stale actions when Windows blocks changes",ShareStatus.Format(false,true,true,Mode.Jis,Mode.Us,true),blocked,"JIS","変更不可",unavailable);

        Check("reopen after saving",ShareStatus.Format(true,true,true,Mode.Us,Mode.Us,true),enabled,"US",same,allowed);
        Check("reopen after reselection",ShareStatus.Format(false,true,true,Mode.Default,Mode.Default,false),blocked,auto,same,unavailable);
        Console.WriteLine("PASS share status "+count);
        return 0;
    }
}
}
