#pragma once

#include <Jolt/Jolt.h>

#include <aurore/core/jobs/job_system.hpp>

#include <Jolt/Core/JobSystemWithBarrier.h>
#include <mutex>
#include <vector>

namespace aurore::physics {

// One adapter per world. Jolt owns dependency resolution and barrier helping.
// Only ready jobs are submitted to the engine pool.
class JoltJobs final : public JPH::JobSystemWithBarrier {
public:
    explicit JoltJobs(core::jobs::Pool& pool);
    ~JoltJobs() override;

    int GetMaxConcurrency() const override;
    JobHandle CreateJob(const char* name, JPH::ColorArg color, const JobFunction& work,
                        JPH::uint32 dependencies) override;
    void CreateJobs(const char* name, JPH::ColorArg color, const JobFunction& work,
                    JobHandle* handles, JPH::uint32 count, JPH::uint32 dependencies) override;

    // A barrier can execute a job before its queued wrapper even starts.
    // Join those wrappers before releasing any tick or world resources.
    void drain();

private:
    void QueueJob(Job* job) override;
    void QueueJobs(Job** jobs, JPH::uint count) override;
    void FreeJob(Job* job) override;

    core::jobs::Pool& pool_;
    std::mutex mutex_;
    std::vector<core::jobs::Pool::Handle> pending_;
    std::vector<core::jobs::Pool::Handle> batch_;
};

} // namespace aurore::physics
