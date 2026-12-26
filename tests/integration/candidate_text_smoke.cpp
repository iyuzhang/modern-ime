#include <QDebug>
#include <QGuiApplication>
#include <QQuickItem>
#include <QQuickView>

namespace {

bool checkCandidateRefresh(QQuickView &view) {
    auto *root = view.rootObject();
    root->setProperty("fontSize", 19);
    root->setProperty("selected", 0);
    const auto render = [&](const QString &preedit) {
        root->setProperty("preedit", preedit);
        QCoreApplication::processEvents();
        return view.grabWindow();
    };
    const auto complete = render(QStringLiteral("nihao"));
    const auto partial = render(QStringLiteral("niha"));
    if (complete.isNull() || partial.isNull() || partial == complete) {
        qCritical() << "Could not distinguish the two candidate lists";
        return false;
    }
    for (const auto &style : {QStringLiteral("pop"), QStringLiteral("soft")}) {
        root->setProperty("animationStyle", style);
        if (render(QStringLiteral("nihao")) != complete || render(QStringLiteral("niha")) != partial) {
            qCritical() << "Updated candidates were not fully visible on the first frame with" << style;
            return false;
        }
    }
    return true;
}

bool checkLabels(QQuickItem *item, int &words, int &hints) {
    const bool word = item->objectName() == QStringLiteral("candidateText");
    const bool hint = item->objectName() == QStringLiteral("candidateAnnotation");
    if (word || hint) {
        if (!item->isVisible() || item->property("lineCount").toInt() != 1 ||
            item->property("truncated").toBool() || item->property("text").toString().isEmpty()) {
            qCritical() << "Short label did not fit on one line:" << item->property("text")
                        << item->property("font") << item->width();
            return false;
        }
        if (word) ++words;
        if (hint) ++hints;
    }

    for (auto *child : item->childItems()) {
        if (!checkLabels(child, words, hints)) return false;
    }
    return true;
}

}  // namespace

int main(int argc, char **argv) {
    QGuiApplication app(argc, argv);
    QQuickView view;
    view.setSource(QUrl(QStringLiteral(MODERN_IME_QML_URL)));
    if (view.status() != QQuickView::Ready) return 1;
    view.show();

    auto *root = view.rootObject();
    const int count = root->property("wordCount").toInt();
    if (count < 2) return 1;
    for (int size = 12; size <= 32; ++size) {
        if (!root->setProperty("fontSize", size)) return 1;
        for (int selected = 0; selected < count; ++selected) {
            if (!root->setProperty("selected", selected)) return 1;
            QCoreApplication::processEvents();
            int words = 0;
            int hints = 0;
            if (!checkLabels(root, words, hints) || words != count || hints != count) {
                qCritical() << "Candidate layout failed at size" << size << "selection" << selected
                            << "words" << words << "annotations" << hints << "expected" << count;
                return 1;
            }
        }
    }
    return checkCandidateRefresh(view) ? 0 : 1;
}
