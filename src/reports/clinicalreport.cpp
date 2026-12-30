#include "pages/notice.h"
#include "clinicalreport.h"
#include <QtWidgets>
#include <QtPrintSupport>
namespace Clinical {
using namespace AdScale;
static QString escape(QString s){return s.isEmpty()?"未记录":s.toHtmlEscaped().replace("\n","<br>");}
static std::optional<double> number(const History &r,QString field){
    if(field=="@ess")return ScoreEngine::evaluate(r.code,r.version,r.answers);
    auto v=r.answers.value(field);if(v.isDouble())return v.toDouble();
    return {};
}
QString value(const History &r,QString field){
    auto n=number(r,field);
    if(n)return QString::number(*n,'g',12);
    auto v=r.answers.value(field);
    auto state=v.toObject()["answer_state"].toString();
    static const QMap<QString,QString> labels{{"unable","无法完成"},{"not_applicable","不适用"},{"blank","留白"},{"skipped","跳过"},{"refused","拒答"},{"unknown","未知"},{"not_tested","未施测"},{"na","无法评定"}};
    if(!state.isEmpty())return labels.value(state,state);
    return v.isString()?v.toString():field=="@ess"?"不可计算":"未采集";
}
QList<QPair<QString,QString>> dimensions(const History &r){
    QList<QPair<QString,QString>> out;
    if(r.code=="ESS" && r.version=="1.0")out.append(qMakePair(QString("@ess"),QString("八项合计（计算）")));
    for(auto item:ScaleCatalog::resolve(r.code,r.version)["fields"].toArray()){
        auto f=item.toObject();
        if(f["type"]!="number")continue;
        auto title=f["label"].toString();
        auto pair=qMakePair(f["id"].toString(),title);
        if(title.contains("总分") && r.code!="ESS")out.prepend(pair);
        else out.append(pair);
    }
    return out;
}
QString summary(const History &r){
    auto fields=dimensions(r);
    QStringList totals;
    for(auto f:fields)if(f.first=="@ess" || f.second.contains("总分"))totals<<f.second+" "+value(r,f.first);
    if(!totals.isEmpty())return totals.join(" / ");
    int n=0;for(auto f:fields)if(number(r,f.first))++n;
    return QString("有效数值 %1 / %2 项").arg(n).arg(fields.size());
}
bool comparable(const History &a,const History &b){
    return a.code==b.code && a.version==b.version && !a.condition.trimmed().isEmpty() &&
        a.condition==b.condition && a.id!=b.id && !ScaleCatalog::resolve(a.code,a.version).isEmpty();
}
QString document(const QList<History> &rows,int type){
    if(rows.isEmpty())return {};
    const auto &p=rows.first();
    QString heading=QStringList{"单量表评估报告","综合评估报告","历史评估对比报告"}.value(type);
    QString sex=p.sex=="Male"?"男":p.sex=="Female"?"女":"未知";
    QString html="<html><head><style>body{font-family:'Microsoft YaHei';color:#213e50;font-size:10pt}h1{font-size:18pt;color:#163f53}h2{font-size:12pt;color:#11747a}td{padding:3px}p{line-height:125%;margin-top:5px;margin-bottom:6px}h2{margin-top:8px;margin-bottom:5px}</style></head><body>";
    html+="<h1>"+heading+"</h1><p>"+escape(p.site)+"　｜　"+escape(p.person)+"　"+sex+"　　院内编号 "+escape(p.number)+"　　出生日期 "+escape(p.birth)+"</p><hr>";
    if(type==2)html+="<p>按评估日期列示。版本、评分条件不一致或条件未知时分列显示，不计算差值。缺失不计作零。</p>";
    int index=0;
    for(const auto &r:rows){
        const History *prior=(type==2 && index+1<rows.size())?&rows.at(index+1):nullptr;
        ++index;
        html+="<h2>"+escape(r.date)+"　"+escape(r.code)+"　v"+escape(r.version)+"　"+(r.edition?QString("归档第 %1 版").arg(r.edition):"历史记录")+"</h2>";
        html+="<p><b>"+escape(summary(r))+"</b>　　评分条件 "+escape(r.condition)+"</p>";
        if(prior){
            if(comparable(r,*prior))html+="<p>括号内为与 "+escape(prior->date)+" 的差值，缺失项不计算。</p>";
            else html+="<p>与 "+escape(prior->date)+" 的版本或条件不一致，或评分条件未知，无法直接比较。</p>";
        }
        auto dims=dimensions(r);
        html+="<table width='100%' cellspacing='1'>";
        int i=0;
        for(const auto &f:dims){
            if(i%2==0)html+="<tr>";
            QString answer=escape(value(r,f.first));
            if(prior && comparable(r,*prior)){
                auto a=number(r,f.first),b=number(*prior,f.first);
                if(a && b)answer+=" ("+QString(*a>*b?"+":"")+QString::number(*a-*b,'g',6)+")";
            }
            html+="<td width='37%' bgcolor='#edf3f5'>"+escape(f.second)+"</td><td width='13%' bgcolor='#f7fafb'>"+answer+"</td>";
            if(++i%2==0)html+="</tr>";
        }
        if(i%2)html+="</tr>";
        html+="</table><p>评估员 "+escape(r.author)+"　　备注 "+escape(r.notes)+"<br>审核 "+escape(r.review)+"<br>记录号 "+escape(r.id)+"</p><hr>";
    }
    return html+"<p>课程原型　·　仅作记录与复核，请结合原始量表阅读。</p></body></html>";
}
static void printText(const QString &html,QPrinter &p){
    QTextDocument doc;
    doc.setHtml(html);
    doc.print(&p);
}
bool pdfFile(QString html,QString path){
    if(!Access::clinical() || !Access::logFile(path,"申请导出报告"))return false;
    if(html.isEmpty() || path.isEmpty())return false;
    QTemporaryFile tmp;
    if(!tmp.open())return false;
    auto temp=tmp.fileName();tmp.close();
    {
        QPrinter printer(QPrinter::HighResolution);
        printer.setOutputFormat(QPrinter::PdfFormat);printer.setOutputFileName(temp);
        printer.setPageSize(QPageSize(QPageSize::A4));printText(html,printer);
        if(printer.printerState()==QPrinter::Error)return false;
    }
    QFile bytes(temp);if(!bytes.open(QIODevice::ReadOnly))return false;
    auto data=bytes.readAll();
    QSaveFile target(path);
    return data.startsWith("%PDF-") && data.trimmed().endsWith("%%EOF") && target.open(QIODevice::WriteOnly)
        && target.write(data)==data.size() && target.commit() && Access::logFile(path,"完成报告导出");
}
void output(QWidget *parent,QString html,bool pdf){
    if(!Access::clinical() || (!pdf && !Access::logFile("report","打印预览"))){
        Notice::warning(parent,"报告","账号权限或审计检查失败");return;
    }
    if(html.isEmpty())return;
    if(pdf){
        auto path=QFileDialog::getSaveFileName(parent,"导出临床报告","评估报告.pdf","PDF (*.pdf)");
        if(path.isEmpty())return;
        if(!path.endsWith(".pdf",Qt::CaseInsensitive))path+=".pdf";
        if(!pdfFile(html,path))Notice::warning(parent,"写入失败","请检查文件权限及磁盘空间");
    }else{
        QPrinter printer(QPrinter::HighResolution);
        QPrintPreviewDialog preview(&printer,parent);
        preview.setWindowTitle("打印预览");
        QObject::connect(&preview,&QPrintPreviewDialog::paintRequested,&preview,[&](QPrinter *p){printText(html,*p);});
        preview.exec();
    }
}
void Chart::paintEvent(QPaintEvent*){
    QPainter p(this);p.fillRect(rect(),Qt::white);p.setRenderHint(QPainter::Antialiasing);
    auto box=rect().adjusted(70,29,-72,-43);
    double lo=0,hi=0;int count=0;
    for(auto &r:data)if(auto v=number(r,field)){lo=count?qMin(lo,*v):*v;hi=count?qMax(hi,*v):*v;++count;}
    if(!count){p.drawText(rect(),Qt::AlignCenter,"暂无可绘制的有效数值");return;}
    if(hi==lo){hi+=1;lo-=1;}
    for(int i=0;i<=4;++i){
        double y=box.top()+box.height()*i/4.;
        p.setPen(QColor("#e3ebef"));p.drawLine(QPointF(box.left(),y),QPointF(box.right(),y));
        p.setPen(QColor("#546e7a"));p.drawText(QRectF(0,y-11,60,22),Qt::AlignRight|Qt::AlignVCenter,QString::number(hi-(hi-lo)*i/4.,'g',5));
    }
    int stride=qMax(1,int(std::ceil(data.size()*120./qMax(1,box.width()))));
    QPointF prev;bool valid=false;
    for(int i=0;i<data.size();++i){
        const auto &r=data.at(i);
        double x=data.size()==1?box.center().x():box.left()+i*box.width()/double(data.size()-1);
        p.setPen(QColor("#546e7a"));
        if(i%stride==0)p.drawText(QRectF(x-62,box.bottom()+9,124,24),Qt::AlignCenter,r.date);
        auto v=number(r,field);
        if(!v){valid=false;continue;}
        QPointF pt(x,box.bottom()-(*v-lo)*box.height()/(hi-lo));
        p.setPen(QPen(QColor("#14757b"),2));
        if(valid && comparable(data.at(i-1),r))p.drawLine(prev,pt);
        p.setBrush(Qt::white);p.drawEllipse(pt,5,5);
        if(i%stride==0)p.drawText(QRectF(x-45,pt.y()-25,90,19),Qt::AlignCenter,value(r,field));
        prev=pt;valid=true;
    }
}
}
