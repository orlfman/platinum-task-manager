// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "windowtasks.h"
#include "toplevel-client.h"

#include <QGuiApplication>
#include <QIdentityProxyModel>
#include <QStandardItemModel>
#include <QTimer>
#include <taskmanager/abstracttasksmodel.h>
#include <taskmanager/windowtasksmodel.h>

#include <cstring>
#include <utility>

namespace
{
using Tasks = About::WindowTasks;
using Roles = TaskManager::AbstractTasksModel;
using Manager = zwlr_foreign_toplevel_manager_v1;
using Handle = zwlr_foreign_toplevel_handle_v1;

// Each subscription has its own registry, lifetime and monotonically
// numbered handles. Never round-trip on the GUI thread.
class List final : public QIdentityProxyModel
{
    struct Window : QStandardItem {
        Handle *handle;
        explicit Window(Handle *h) : handle(h) {}
        ~Window() override { zwlr_foreign_toplevel_handle_v1_destroy(handle); }
    };
    static Window *window(void *data) { return static_cast<Window *>(data); }
    static List *list(void *data) { return static_cast<List *>(data); }

    static void title(void *data, Handle *, const char *value)
    {
        window(data)->setText(QString::fromUtf8(value));
    }
    static void app(void *data, Handle *, const char *value)
    {
        auto *item = window(data);
        item->setData(true, Tasks::Incomplete);
        item->setData(QString::fromUtf8(value), Roles::AppId);
    }
    static void parentChanged(void *data, Handle *, Handle *parent)
    {
        auto *item = window(data);
        item->setData(true, Tasks::Incomplete);
        const auto *owner = parent ? window(zwlr_foreign_toplevel_handle_v1_get_user_data(parent)) : nullptr;
        const auto id = owner ? owner->data(Tasks::Handle) : QVariant();
        item->setData(id, Tasks::ParentHandle);
    }
    static void output(void *, Handle *, wl_output *) {}
    static void state(void *, Handle *, wl_array *) {}
    static void done(void *data, Handle *) { window(data)->setData(false, Tasks::Incomplete); }
    static void closed(void *data, Handle *)
    {
        auto *item = window(data);
        item->model()->removeRow(item->row());
    }
    static void toplevel(void *data, Manager *, Handle *handle)
    {
        static const zwlr_foreign_toplevel_handle_v1_listener listener{
            title, app, output, output, state, done, closed, parentChanged};
        auto *self = list(data);
        auto *item = new Window(handle);
        item->setData(++self->serial, Tasks::Handle);
        item->setData(true, Tasks::Incomplete);
        zwlr_foreign_toplevel_handle_v1_add_listener(handle, &listener, item);
        self->windows.appendRow(item);
    }
    static void finished(void *data, Manager *manager)
    {
        zwlr_foreign_toplevel_manager_v1_destroy(manager);
        auto *self = list(data);
        self->manager = nullptr;
        if (self->stopping)
            self->deleteLater();
        else
            self->lost();
    }
    static void global(void *data, wl_registry *, uint32_t id, const char *name, uint32_t version)
    {
        auto *self = list(data);
        if (!std::strcmp(name, "org_kde_plasma_window_management")) {
            self->kwin = id;
            if (self->kind == Tasks::Foreign)
                self->lost();
        } else if (!std::strcmp(name, zwlr_foreign_toplevel_manager_v1_interface.name) && version >= 3) {
            self->foreign = id;
        }
    }
    static void removed(void *data, wl_registry *, uint32_t id)
    {
        auto *self = list(data);
        if (id == self->kwin || (!self->kwin && id == self->foreign))
            self->lost();
    }
    static void ready(void *data, wl_callback *callback, uint32_t)
    {
        auto *self = list(data);
        wl_callback_destroy(callback);
        self->sync = nullptr;
        QTimer::singleShot(0, self, &List::select);
    }
    void lost()
    {
        kind = Tasks::Unavailable;
        beginResetModel();
        endResetModel();
    }
    void select()
    {
        if (kind != Tasks::Discovering)
            return;
        if (kwin) {
            auto *model = new TaskManager::WindowTasksModel(this);
            if (kind == Tasks::Discovering) {
                kind = Tasks::KWin;
                setSourceModel(model);
            }
            return;
        }
        if (foreign) {
            manager = static_cast<Manager *>(wl_registry_bind(registry, foreign,
                &zwlr_foreign_toplevel_manager_v1_interface, 3));
            if (manager) {
                static const zwlr_foreign_toplevel_manager_v1_listener listener{toplevel, finished};
                zwlr_foreign_toplevel_manager_v1_add_listener(manager, &listener, this);
                kind = Tasks::Foreign;
                setSourceModel(&windows);
                return;
            }
        }
        lost();
    }

    wl_registry *registry = nullptr;
    wl_callback *sync = nullptr;
    Manager *manager = nullptr;
    bool stopping = false;
    uint32_t kwin = 0, foreign = 0;
    int serial = 0;
    QStandardItemModel windows;

public:
    Tasks::Kind kind = Tasks::Discovering;

    explicit List(QObject *parent) : QIdentityProxyModel(parent)
    {
        const auto *native = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
        if (!native) {
            // Keep the existing LibTaskManager path on X11.
            kind = Tasks::KWin;
            setSourceModel(new TaskManager::WindowTasksModel(this));
            return;
        }
        static const wl_registry_listener globals{global, removed};
        static const wl_callback_listener callback{ready};
        auto *display = native->display();
        registry = wl_display_get_registry(display);
        sync = wl_display_sync(display);
        if (!registry || !sync) {
            kind = Tasks::Unavailable;
            return;
        }
        wl_registry_add_listener(registry, &globals, this);
        wl_callback_add_listener(sync, &callback, this);
    }

    void release()
    {
        if (!manager) {
            deleteLater();
            return;
        }
        // Keep *all* handles alive until finished. Events in flight may
        // introduce new handles or refer to an existing one as a parent.
        stopping = true;
        zwlr_foreign_toplevel_manager_v1_stop(manager);
    }

    ~List() override
    {
        setSourceModel(nullptr);
        windows.clear();
        if (manager) {
            if (!stopping)
                zwlr_foreign_toplevel_manager_v1_stop(manager);
            zwlr_foreign_toplevel_manager_v1_destroy(manager);
        }
        if (sync)
            wl_callback_destroy(sync);
        if (registry)
            wl_registry_destroy(registry);
    }

    void ask(const QModelIndex &index)
    {
        if (kind == Tasks::KWin)
            static_cast<TaskManager::WindowTasksModel *>(sourceModel())->requestClose(mapToSource(index));
        else if (kind == Tasks::Foreign && !index.data(Tasks::Incomplete).toBool())
            zwlr_foreign_toplevel_handle_v1_close(static_cast<Window *>(windows.item(index.row()))->handle);
    }
};
}

class Plugin final : public QObject, public About::WindowTasks
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "io.github.orlfman.PlatinumTaskManager.WindowTasks/2")
    Q_INTERFACES(About::WindowTasks)
public:
    Plugin()
    {
        appId = Roles::AppId;
        pid = Roles::AppPid;
        closable = Roles::IsClosable;
    }

    void release(QAbstractItemModel *model) override { static_cast<List *>(model)->release(); }
    Kind kind(QAbstractItemModel *model) const override { return static_cast<List *>(model)->kind; }
    QAbstractItemModel *create(QObject *parent) override { return new List(parent); }
    void closeWindow(QAbstractItemModel *model, const QModelIndex &index) override
    {
        static_cast<List *>(model)->ask(index);
    }
};
#include "windowtasks.moc"
