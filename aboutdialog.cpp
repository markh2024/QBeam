#include "aboutdialog.h"

#include <QDialogButtonBox>
#include <QLabel>
#include <QPixmap>
#include <QVBoxLayout>

AboutDialog::AboutDialog(QWidget* parent) : QDialog(parent) {
    setWindowTitle("About Author");
    auto* layout = new QVBoxLayout(this);

    // Photo is embedded in the program (see qt_add_resources in CMakeLists.txt)
    auto* picture = new QLabel(this);
    picture->setPixmap(QPixmap(":/MeLatest.png")
        .scaled(180, 180, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    layout->addWidget(picture, 0, Qt::AlignHCenter);

    auto* info = new QLabel(QString(R"(<h2>MD Harrington</h2><p>Elite Services<br>Kent, London UK</p>
<p><i>Veni, vidi, vici</i> (I came, I saw, I conquered)</p>
<p>Engineer with a multifaceted career across<br>numerous industries, largely self-taught.</p>
<div>%1 %2 %3 %4</div>)")
       .arg("<div style='text-align:left;'><a style='color:#1f6fb2;' href='https://eliteprojects.x10host.com/'>Homepage</a></div>",
             "<div style='text-align:left;'><a style='color:#1f6fb2;' href='https://www.facebook.com/mark.harrington.14289'>Facebook</a></div>",
             "<div style='text-align:left;'><a style='color:#1f6fb2;' href='https://www.instagram.com/markukh2021'>Instagram</a></div>",
             "<div style='text-align:left;'><a style='color:#1f6fb2;' href='https://www.threads.net/@markukh2021'>Threads</a></div>"
             "<div style='text-align:left;'><a style='color:#1f6fb2;' href='https://github.com/markh2024'>GitHub</a></div>"), this);
    info->setAlignment(Qt::AlignCenter);
    info->setOpenExternalLinks(true);
    layout->addWidget(info);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}
