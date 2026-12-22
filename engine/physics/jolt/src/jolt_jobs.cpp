#include "jolt_jobs.hpp"

#include <Jolt/Physics/PhysicsSettings.h>

namespace aurore::physics {

JoltJobs::JoltJobs(core::jobs::Pool& pool)
    : JobSystemWithBarrier(JPH::cMaxPhysicsBarriers), pool_(pool) {}

JoltJobs::~JoltJobs() {
    drain();
}

int JoltJobs::GetMaxConcurrency() const {
    // The calling thread participates through Jolt's barrier.
    return static_cast<int>(pool_.worker_count()) + 1;
}

JoltJobs::JobHandle JoltJobs::CreateJob(const char* name, JPH::ColorArg color,
                                        const JobFunction& work, JPH::uint32 dependencies) {
    auto* job = new Job(name, color, this, work, dependencies);
    JobHandle handle(job);
    if (dependencies == 0) {
        QueueJob(job);
    }
    return handle;
}

void JoltJobs::CreateJobs(const char* name, JPH::ColorArg color, const JobFunction& work,
                          JobHandle* handles, JPH::uint32 count, JPH::uint32 dependencies) {
    // Every handle must be set before any job runs: a running job may use its siblings' handles.
    for (JPH::uint32 i = 0; i < count; ++i) {
        handles[i] = JobHandle(new Job(name, color, this, work, dependencies));
    }
    if (dependencies == 0) {
        for (JPH::uint32 i = 0; i < count; ++i) {
            QueueJob(handles[i].GetPtr());
        }
    }
}

void JoltJobs::FreeJob(Job* job) {
    delete job;
}

void JoltJobs::QueueJob(Job* job) {
    // Ref retains the job across a barrier race. Release on execution even
    // when the scheduler keeps the completed callable until the next drain.
    auto task = pool_.submit([retained = JPH::Ref<Job>(job)]() mutable {
        retained->Execute();
        retained = nullptr;
    });
    // Submission may execute inline and queue further jobs. Lock only for insertion.
    try {
        const std::lock_guard lock(mutex_);
        pending_.push_back(task);
    } catch (...) {
        pool_.wait(task);
        throw;
    }
}

void JoltJobs::QueueJobs(Job** jobs, JPH::uint count) {
    for (JPH::uint i = 0; i < count; ++i) {
        QueueJob(jobs[i]);
    }
}

void JoltJobs::drain() {
    for (;;) {
        {
            const std::lock_guard lock(mutex_);
            if (pending_.empty()) {
                return;
            }
            batch_.swap(pending_);
        }
        for (const auto& task : batch_) {
            pool_.wait(task);
        }
        batch_.clear();
    }
}

} // namespace aurore::physics
