namespace KeyPair {
internal static class ShareStatus {
    static string Label(Mode mode) {
        switch(mode) {
            case Mode.Jis:return "JIS";
            case Mode.Us:return "US";
            case Mode.Default:return "AUTO（個別指定なし）";
            default:return null;
        }
    }
    internal static string Format(bool automatic,bool deviceSelected,bool currentRead,Mode current,Mode choice,bool canRestore) {
        string saved="機器未選択";
        string pending="未選択";
        bool restore=false;
        if(deviceSelected) {
            string savedLabel=Label(current);
            saved=currentRead?(savedLabel??"未対応"):"確認不可";
            restore=automatic && currentRead && savedLabel!=null && canRestore;
            if(choice!=Mode.Other) {
                string choiceLabel=Label(choice);
                if(!currentRead)pending="確認不可";
                else if(savedLabel==null || choiceLabel==null)pending="未対応";
                else if(choice==current)pending="なし（保存済みと同じ）";
                else if(!automatic)pending="変更不可";
                else pending=choiceLabel;
            }
        }
        return "Windows 側の判定　"+(automatic?"接続機器ごとの配列が有効":"Windows の設定を確認")+"\n"+
            "保存済みの個別設定　"+saved+"\n"+
            "未保存の変更　"+pending+"\n"+
            "前の設定に戻す　"+(restore?"利用可":"利用不可")+"\n\n"+
            "このアプリの画面上の状態です。保存した指定と実際の入力結果は異なる場合があります。";
    }
}
}
