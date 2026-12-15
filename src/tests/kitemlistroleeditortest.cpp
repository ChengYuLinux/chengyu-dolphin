/*
 * SPDX-FileCopyrightText: 2026 ChengYuLinux
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "kitemviews/private/kitemlistroleeditor.h"
#include "kitemviews/kfileitemlistview.h"
#include "kitemviews/kfileitemmodel.h"
#include "kitemviews/kitemlistcontainer.h"
#include "kitemviews/kitemlistcontroller.h"
#include "kitemviews/kstandarditemlistwidget.h"
#include "testdir.h"

#include <QApplication>
#include <QFileInfo>
#include <QImage>
#include <QPainter>
#include <QPalette>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QStyleOptionGraphicsItem>
#include <QTest>
#include <QTextLayout>

class KItemListRoleEditorTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void testIconRenameDrawsOneCopyAndKeepsWrappedCaret();
    void testDetailsRenameKeepsExtensionSelection();

private:
    struct View {
        TestDir *dir = nullptr;
        KFileItemModel *model = nullptr;
        KFileItemListView *listView = nullptr;
        KItemListController *controller = nullptr;
        KItemListContainer *container = nullptr;
    };

    bool createView(View &view, KFileItemListView::ItemLayout layout, const QStringList &files, const QSizeF &itemSize);
    void destroyView(View &view);
    KStandardItemListWidget *itemWidget(const View &view, const QString &name) const;
    KItemListRoleEditor *openEditor(const View &view, const QString &name) const;
    int textInk(KStandardItemListWidget *widget, QWidget *viewport) const;
    static void useTransparentViewBase();
};

void KItemListRoleEditorTest::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    useTransparentViewBase();
}

void KItemListRoleEditorTest::useTransparentViewBase()
{
    QPalette palette = QApplication::palette();
    const QPalette::ColorGroup groups[] = {QPalette::Active, QPalette::Inactive, QPalette::Disabled};
    for (const QPalette::ColorGroup group : groups) {
        QColor base = palette.color(group, QPalette::Base);
        base.setAlpha(0);
        palette.setColor(group, QPalette::Base, base);
    }
    QApplication::setPalette(palette);
}

bool KItemListRoleEditorTest::createView(View &view, KFileItemListView::ItemLayout layout, const QStringList &files, const QSizeF &itemSize)
{
    view.dir = new TestDir();
    view.dir->createFiles(files);
    view.model = new KFileItemModel();
    view.listView = new KFileItemListView();
    view.controller = new KItemListController(view.model, view.listView, this);
    view.model->setParent(view.controller);
    view.container = new KItemListContainer(view.controller);
#ifndef QT_NO_ACCESSIBILITY
    view.listView->setAccessibleParentsObject(view.container);
#endif
    view.controller = view.container->controller();
    view.listView->setItemLayout(layout);
    view.listView->setItemSize(itemSize);
    view.container->resize(900, 700);
    view.container->show();
    if (!QTest::qWaitForWindowExposed(view.container)) {
        return false;
    }

    view.model->loadDirectory(view.dir->url());
    QSignalSpy loaded(view.model, &KFileItemModel::directoryLoadingCompleted);
    if (!loaded.isValid() || !loaded.wait()) {
        return false;
    }
    QApplication::processEvents();
    return true;
}

void KItemListRoleEditorTest::destroyView(View &view)
{
    delete view.container;
    view.container = nullptr;
    delete view.dir;
    view.dir = nullptr;
    view.model = nullptr;
    view.listView = nullptr;
    view.controller = nullptr;
}

KStandardItemListWidget *KItemListRoleEditorTest::itemWidget(const View &view, const QString &name) const
{
    const QUrl url = QUrl::fromLocalFile(view.dir->path() + QLatin1Char('/') + name);
    const int index = view.model->index(url);
    if (index < 0) {
        return nullptr;
    }
    const auto widgets = view.listView->visibleItemListWidgets();
    for (KItemListWidget *widget : widgets) {
        if (widget->index() == index) {
            return qobject_cast<KStandardItemListWidget *>(widget);
        }
    }
    return nullptr;
}

KItemListRoleEditor *KItemListRoleEditorTest::openEditor(const View &view, const QString &name) const
{
    const QUrl url = QUrl::fromLocalFile(view.dir->path() + QLatin1Char('/') + name);
    const int index = view.model->index(url);
    if (index < 0) {
        return nullptr;
    }
    view.listView->editRole(index, "text");
    QApplication::processEvents();
    const auto editors = view.container->findChildren<KItemListRoleEditor *>();
    for (KItemListRoleEditor *editor : editors) {
        if (editor->isVisible()) {
            return editor;
        }
    }
    return nullptr;
}

int KItemListRoleEditorTest::textInk(KStandardItemListWidget *widget, QWidget *viewport) const
{
    QImage image(widget->size().toSize(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::red);
    QPainter painter(&image);
    QStyleOptionGraphicsItem option;
    widget->paint(&painter, &option, viewport);
    painter.end();

    const QRect bounds = widget->textRect().toAlignedRect().intersected(image.rect());
    int ink = 0;
    for (int y = bounds.top(); y <= bounds.bottom(); ++y) {
        for (int x = bounds.left(); x <= bounds.right(); ++x) {
            if (image.pixelColor(x, y) != QColor(Qt::red)) {
                ++ink;
            }
        }
    }
    return ink;
}

void KItemListRoleEditorTest::testIconRenameDrawsOneCopyAndKeepsWrappedCaret()
{
    const QString name = QStringLiteral("orca-linux.AppImage");
    const QString chinese = QStringLiteral("很长的中文文件名用于跨行重命名.txt");
    const QString plain = QStringLiteral("README");
    View view;
    QVERIFY(createView(view, KFileItemListView::IconsLayout, {name, chinese, plain, QStringLiteral("简短.txt")}, QSizeF(88, 180)));

    KItemListRoleEditor *editor = openEditor(view, name);
    QVERIFY(editor);
    QVERIFY(editor->isVisible());
    QCOMPARE(editor->toPlainText(), name);
    QVERIFY(!editor->toPlainText().contains(QChar(0x2026)));
    QVERIFY(!editor->toPlainText().contains(QChar(0x200B)));

    const QPalette::ColorGroup groups[] = {QPalette::Active, QPalette::Inactive, QPalette::Disabled};
    for (const QPalette::ColorGroup group : groups) {
        QCOMPARE(editor->palette().color(group, QPalette::Base).alpha(), 255);
        QCOMPARE(editor->viewport()->palette().color(group, QPalette::Base).alpha(), 255);
    }
    QCOMPARE(editor->viewport()->autoFillBackground(), true);

    KStandardItemListWidget *widget = itemWidget(view, name);
    QVERIFY(widget);
    QCOMPARE(textInk(widget, view.container->viewport()), 0);

    QCOMPARE(editor->textCursor().selectedText(), QStringLiteral("orca-linux"));

    editor->setFrameStyle(QFrame::StyledPanel | QFrame::Sunken);
    QVERIFY(editor->frameWidth() > 0);
    editor->autoAdjustSize();
    const qreal contentWidth = editor->width() - 2.0 * editor->frameWidth();
    QCOMPARE(editor->document()->textWidth(), contentWidth);

    QTextLayout *layout = editor->document()->firstBlock().layout();
    QVERIFY(layout);
    QVERIFY(layout->lineCount() >= 2);
    const QTextLine secondLine = layout->lineAt(1);
    QVERIFY(secondLine.textLength() > 0);

    QTest::keyClick(editor, Qt::Key_Right);
    QCOMPARE(editor->textCursor().hasSelection(), false);
    QTest::keyClick(editor, Qt::Key_Down);
    const int caretPosition = editor->textCursor().position();
    QVERIFY(caretPosition >= secondLine.textStart());
    QVERIFY(caretPosition <= secondLine.textStart() + secondLine.textLength());
    const QRect caret = editor->cursorRect();
    QVERIFY(caret.center().y() >= qRound(secondLine.y()) - 1);
    QVERIFY(caret.center().y() <= qRound(secondLine.y() + secondLine.height()) + editor->frameWidth());

    const QString beforeSelection = editor->textCursor().selectedText();
    QTest::keyClick(editor, Qt::Key_Right, Qt::ShiftModifier);
    QVERIFY(!editor->textCursor().selectedText().isEmpty());
    QVERIFY(editor->textCursor().selectedText() != beforeSelection);
    // A selection is replaced by the next character. Collapse it first so Z is inserted.
    QTest::keyClick(editor, Qt::Key_Right);
    QVERIFY(!editor->textCursor().hasSelection());
    QTest::keyClicks(editor, QStringLiteral("Z"));
    QCOMPARE(editor->toPlainText().contains(QLatin1Char('Z')), true);
    QVERIFY(!editor->toPlainText().contains(QChar(0x2026)));
    QCOMPARE(editor->toPlainText().size(), name.size() + 1);

    QTest::keyClick(editor, Qt::Key_Escape);
    QVERIFY(!editor->isVisible());
    QCOMPARE(QFileInfo(view.dir->path() + QLatin1Char('/') + name).fileName(), name);
    widget = itemWidget(view, name);
    QVERIFY(widget);
    QVERIFY(textInk(widget, view.container->viewport()) > 0);

    editor = openEditor(view, chinese);
    QVERIFY(editor);
    QCOMPARE(editor->toPlainText(), chinese);
    QCOMPARE(editor->textCursor().selectedText(), QStringLiteral("很长的中文文件名用于跨行重命名"));
    QVERIFY(editor->document()->firstBlock().layout()->lineCount() >= 2);
    QTest::keyClick(editor, Qt::Key_Escape);

    editor = openEditor(view, plain);
    QVERIFY(editor);
    QCOMPARE(editor->textCursor().selectedText(), plain);
    QTest::keyClick(editor, Qt::Key_Escape);

    editor = openEditor(view, QStringLiteral("简短.txt"));
    QVERIFY(editor);
    QCOMPARE(editor->toPlainText(), QStringLiteral("简短.txt"));
    QCOMPARE(editor->textCursor().selectedText(), QStringLiteral("简短"));
    QTest::keyClick(editor, Qt::Key_Escape);

    destroyView(view);
}

void KItemListRoleEditorTest::testDetailsRenameKeepsExtensionSelection()
{
    const QString name = QStringLiteral("orca-linux.AppImage");
    View view;
    QVERIFY(createView(view, KFileItemListView::DetailsLayout, {name, QStringLiteral("notes.txt")}, QSizeF(420, 28)));

    KItemListRoleEditor *editor = openEditor(view, name);
    QVERIFY(editor);
    QCOMPARE(editor->toPlainText(), name);
    QVERIFY(!editor->toPlainText().contains(QChar(0x2026)));
    QCOMPARE(editor->textCursor().selectedText(), QStringLiteral("orca-linux"));
    QCOMPARE(editor->palette().color(QPalette::Active, QPalette::Base).alpha(), 255);

    KStandardItemListWidget *widget = itemWidget(view, name);
    QVERIFY(widget);
    QCOMPARE(textInk(widget, view.container->viewport()), 0);

    QSignalSpy finished(view.listView, &KItemListView::roleEditingFinished);
    QTest::keyClick(editor, Qt::Key_Return);
    QCOMPARE(finished.count(), 1);
    QVERIFY(!editor->isVisible());

    editor = openEditor(view, QStringLiteral("notes.txt"));
    QVERIFY(editor);
    QCOMPARE(editor->textCursor().selectedText(), QStringLiteral("notes"));
    QTest::keyClick(editor, Qt::Key_Escape);
    QVERIFY(!editor->isVisible());
    QCOMPARE(QFileInfo(view.dir->path() + QLatin1Char('/') + QStringLiteral("notes.txt")).exists(), true);

    destroyView(view);
}

QTEST_MAIN(KItemListRoleEditorTest)

#include "kitemlistroleeditortest.moc"
