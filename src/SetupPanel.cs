using System;
using System.Drawing;
using System.Windows.Forms;

static class SetupPanel {
    static Label TextRow(string name,string text,int width,int gap) {
        return new Label {Name=name,Text=text,UseMnemonic=false,AutoSize=true,
            MaximumSize=new Size(width,0),Anchor=AnchorStyles.Left|AnchorStyles.Right,
            Margin=new Padding(0,0,0,gap)};
    }
    static Button ActionButton(string name,string title,int gap) {
        return new Button {Name=name,Text=title,AutoSize=true,AutoSizeMode=AutoSizeMode.GrowAndShrink,
            UseMnemonic=false,Padding=new Padding(gap,2,gap,2),Margin=new Padding(0,0,gap,0)};
    }
    internal static Form Create(AppText ui,string shellName,Func<string> readStatus,Func<bool,string> action) {
        var f=new Form {Text=ui["name"],Font=SystemFonts.MessageBoxFont,
            AutoScaleMode=AutoScaleMode.Font,AutoSize=true,AutoSizeMode=AutoSizeMode.GrowAndShrink,
            FormBorderStyle=FormBorderStyle.FixedDialog,MaximizeBox=false,MinimizeBox=false,
            StartPosition=FormStartPosition.CenterScreen,
            RightToLeft=ui.Rtl?RightToLeft.Yes:RightToLeft.No,RightToLeftLayout=ui.Rtl};
        int line=f.Font.Height, gap=Math.Max(5,line/2);
        int width=Math.Min(31*line,Math.Max(200,Screen.FromControl(f).WorkingArea.Width-5*line));
        var table=new TableLayoutPanel {AutoSize=true,AutoSizeMode=AutoSizeMode.GrowAndShrink,
            Dock=DockStyle.Fill,ColumnCount=1,RowCount=4,Padding=new Padding(line),Margin=Padding.Empty};
        table.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute,width));
        for(int row=0;row<4;++row) table.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        table.Controls.Add(TextRow("Purpose",ui["purpose"],width,gap),0,0);
        table.Controls.Add(TextRow("Guide",ui.F("guide",shellName),width,line),0,1);
        string last=readStatus();
        var status=TextRow("Status",ui.F("status",last),width,line);
        table.Controls.Add(status,0,2);
        var actions=new FlowLayoutPanel {AutoSize=true,AutoSizeMode=AutoSizeMode.GrowAndShrink,
            Dock=DockStyle.Fill,WrapContents=true,Margin=Padding.Empty};
        Button on=ActionButton("Install",ui["install"],gap), off=ActionButton("Uninstall",ui["uninstall"],gap),
               close=ActionButton("Close",ui["close"],gap);
        close.DialogResult=DialogResult.Cancel;
        close.Click+=delegate {f.Close();};
        Action<bool> run=delegate(bool install) {
            try {status.Text=action(install);last=readStatus();}
            catch(Exception e) {
                MessageBoxOptions options=ui.Rtl?MessageBoxOptions.RtlReading|MessageBoxOptions.RightAlign:0;
                MessageBox.Show(f,e.Message,ui["name"],MessageBoxButtons.OK,MessageBoxIcon.Error,
                                MessageBoxDefaultButton.Button1,options);
                last=readStatus();status.Text=ui.F("status",last);
            }
        };
        on.Click+=delegate {run(true);};off.Click+=delegate {run(false);};
        actions.Controls.AddRange(new Control[]{on,off,close}); table.Controls.Add(actions,0,3);
        f.Controls.Add(table); f.CancelButton=close;
        var timer=new Timer {Interval=1000};
        timer.Tick+=delegate {
            string current=readStatus();
            if(current!=last) {last=current;status.Text=ui.F("status",current);}
        };
        f.Shown+=delegate {timer.Start();}; f.Disposed+=delegate {timer.Dispose();};
        return f;
    }
}
