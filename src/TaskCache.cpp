#include "TaskCache.h"

#include <algorithm>

const std::vector<TaskRow>& TaskCache::All() {
    Sync();
    return all_;
}

const std::vector<TaskRow>& TaskCache::Open() {
    Sync();
    return open_;
}

std::vector<TaskRow> TaskCache::SelectableWith(int currentTask) {
    Sync();
    std::vector<TaskRow> list = open_;
    for (const TaskRow& t : list) {
        if (t.id == currentTask) return list;
    }
    for (const TaskRow& t : all_) {
        if (t.id == currentTask) {
            list.push_back(t);
            std::stable_sort(list.begin(), list.end(), TaskLess);
            break;
        }
    }
    return list;
}

const TaskRow* TaskCache::Find(int id) {
    Sync();
    for (const TaskRow& t : all_) {
        if (t.id == id) return &t;
    }
    return nullptr;
}

void TaskCache::Sync() {
    if (loaded_ && version_ == db_.Version()) return;

    all_.clear();
    open_.clear();
    error_.clear();
    if (db_.IsOpen() && !db_.ListTasks(all_)) error_ = db_.Error();

    std::stable_sort(all_.begin(), all_.end(), TaskLess);
    for (const TaskRow& t : all_) {
        if (!IsClosed(t.prioridade)) open_.push_back(t);
    }

    version_ = db_.Version();
    loaded_  = true;
}
