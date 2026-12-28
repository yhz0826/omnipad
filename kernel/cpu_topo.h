// SPDX-License-Identifier: GPL-3.0-or-later

// Host big.LITTLE CPU topology detection for the hw.perflevel* sysctls.
// Initialized once in main() before launchd forks so all guest processes inherit the
// parsed cluster counts without re-reading sysfs.
//
// Dimensity 9400+ (MT6991) optimization: tri-cluster 1+3+4 design
//   policy0: 4x Cortex-A720 @ 2.40 GHz (efficiency)
//   policy4: 3x Cortex-X4 @ 3.30 GHz (performance)
//   policy7: 1x Cortex-X925 @ 3.73 GHz (prime)
#pragma once

#include <dirent.h>
#include <sched.h>
#include <unistd.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "log.h"

namespace idroid::cpu_topo {

struct Info {
  int total = 1;
  int p_cpus = 1;
  int e_cpus = 0;
  bool heterogeneous = false;
  // Tri-cluster support (Dimensity 9400+)
  bool tri_cluster = false;
  int prime_cpus = 0;
  int perf_cpus = 0;
  int eff_cpus = 0;
  cpu_set_t all_mask;
  cpu_set_t p_mask;
  cpu_set_t e_mask;
  cpu_set_t prime_mask;
  cpu_set_t perf_mask;
  cpu_set_t eff_mask;
};

struct Policy {
  long max_khz;
  cpu_set_t mask;
  int count;
};

struct RawPolicy {
  long cpuinfo_khz;
  long scaling_khz;
  cpu_set_t mask;
  int count;
};

inline int clamp_cpu_set(int ncpu, const cpu_set_t& src, cpu_set_t* dst) {
  CPU_ZERO(dst);
  int count = 0;
  for (int c = 0; c < ncpu && c < CPU_SETSIZE; ++c) {
    if (CPU_ISSET(c, &src)) {
      CPU_SET(c, dst);
      ++count;
    }
  }
  return count;
}

// Picks one uniform frequency source across in-range policies so a thermally capped
// scaling_max_freq on one cluster is never mixed with cpuinfo_max_freq on another,
// and out-of-range (>= ncpu) policies cannot skew source selection.
inline int resolve_policy_freqs(int ncpu, const RawPolicy* raw, int nraw, Policy* out, int cap) {
  if (!raw || !out || nraw <= 0 || cap <= 0) return 0;
  if (ncpu < 1) ncpu = 1;
  if (ncpu > CPU_SETSIZE) ncpu = CPU_SETSIZE;
  int n_cpuinfo = 0, n_scaling = 0;
  for (int i = 0; i < nraw; ++i) {
    cpu_set_t in_range;
    if (clamp_cpu_set(ncpu, raw[i].mask, &in_range) <= 0) continue;
    if (raw[i].cpuinfo_khz > 0) ++n_cpuinfo;
    if (raw[i].scaling_khz > 0) ++n_scaling;
  }
  const bool use_cpuinfo = (n_cpuinfo > 0 && n_cpuinfo >= n_scaling);
  int npol = 0;
  for (int i = 0; i < nraw && npol < cap; ++i) {
    cpu_set_t in_range;
    const int count = clamp_cpu_set(ncpu, raw[i].mask, &in_range);
    if (count <= 0) continue;
    const long khz = use_cpuinfo ? raw[i].cpuinfo_khz : raw[i].scaling_khz;
    if (khz <= 0) continue;
    out[npol].max_khz = khz;
    out[npol].mask = in_range;
    out[npol].count = count;
    ++npol;
  }
  return npol;
}

inline Info g_info;
inline bool g_initialized = false;

inline void parse_cpu_list(const char* s, cpu_set_t* out, int* count) {
  const char* p = s;
  while (*p) {
    while (*p == ' ' || *p == '\t' || *p == ',' || *p == '\n' || *p == '\r') ++p;
    if (!*p) break;
    char* end = nullptr;
    long a = strtol(p, &end, 10);
    if (end == p) break;
    p = end;
    long b = a;
    if (*p == '-') {
      b = strtol(p + 1, &end, 10);
      if (end > p + 1) p = end;
    }
    for (long c = a; c <= b && c >= 0 && c < CPU_SETSIZE; ++c) {
      if (!CPU_ISSET(static_cast<int>(c), out)) {
        CPU_SET(static_cast<int>(c), out);
        ++(*count);
      }
    }
  }
}

inline Info classify(int ncpu, const Policy* policies, int npol, const cpu_set_t* online = nullptr) {
  if (ncpu < 1) ncpu = 1;
  if (ncpu > CPU_SETSIZE) ncpu = CPU_SETSIZE;

  Info out{};
  out.total = ncpu;
  out.p_cpus = ncpu;
  out.e_cpus = 0;
  out.heterogeneous = false;
  out.tri_cluster = false;
  CPU_ZERO(&out.all_mask);
  CPU_ZERO(&out.p_mask);
  CPU_ZERO(&out.e_mask);
  CPU_ZERO(&out.prime_mask);
  CPU_ZERO(&out.perf_mask);
  CPU_ZERO(&out.eff_mask);
  for (int i = 0; i < ncpu; ++i) CPU_SET(i, &out.all_mask);

  if (!policies || npol <= 0) return out;

  const bool have_online = online && CPU_COUNT(online) > 0;

  auto has_in_range_cpu = [ncpu](const cpu_set_t& m) {
    for (int c = 0; c < ncpu; ++c) {
      if (CPU_ISSET(c, &m)) return true;
    }
    return false;
  };

  // Collect valid policies sorted by frequency
  struct FreqPolicy {
    long khz;
    cpu_set_t mask;
    int count;
  };
  FreqPolicy sorted[16]{};
  int nsorted = 0;
  for (int i = 0; i < npol; ++i) {
    if (policies[i].max_khz <= 0 || !has_in_range_cpu(policies[i].mask)) continue;
    sorted[nsorted].khz = policies[i].max_khz;
    sorted[nsorted].mask = policies[i].mask;
    sorted[nsorted].count = policies[i].count;
    ++nsorted;
  }
  // Sort by frequency ascending
  for (int i = 1; i < nsorted; ++i) {
    FreqPolicy key = sorted[i];
    int j = i - 1;
    while (j >= 0 && sorted[j].khz > key.khz) {
      sorted[j + 1] = sorted[j];
      --j;
    }
    sorted[j + 1] = key;
  }

  if (nsorted < 2) return out;

  // Check for tri-cluster: 3 distinct frequency tiers
  if (nsorted >= 3) {
    // Check frequency separation: at least 10% between tiers
    bool tri_ok = true;
    for (int i = 1; i < nsorted; ++i) {
      if (static_cast<uint64_t>(sorted[i].khz - sorted[i-1].khz) * 10 <
          static_cast<uint64_t>(sorted[i-1].khz)) {
        tri_ok = false;
        break;
      }
    }
    if (tri_ok) {
      // Dimensity 9400+ style: efficiency + performance + prime
      // Assign: lowest = efficiency, middle = performance, highest = prime
      CPU_OR(&out.eff_mask, &out.eff_mask, &sorted[0].mask);
      CPU_OR(&out.perf_mask, &out.perf_mask, &sorted[1].mask);
      CPU_OR(&out.prime_mask, &out.prime_mask, &sorted[2].mask);
      // If more than 3 clusters, merge middle ones into performance
      for (int i = 2; i < nsorted - 1; ++i) {
        CPU_OR(&out.perf_mask, &out.perf_mask, &sorted[i].mask);
      }
      out.eff_cpus = CPU_COUNT(&out.eff_mask);
      out.perf_cpus = CPU_COUNT(&out.perf_mask);
      out.prime_cpus = CPU_COUNT(&out.prime_mask);
      out.tri_cluster = true;
      out.heterogeneous = true;
      // P-cores = performance + prime, E-cores = efficiency
      CPU_OR(&out.p_mask, &out.perf_mask, &out.prime_mask);
      CPU_OR(&out.e_mask, &out.e_mask, &out.eff_mask);
      out.p_cpus = out.perf_cpus + out.prime_cpus;
      out.e_cpus = out.eff_cpus;
    }
  }

  // Fallback to bi-cluster if tri-cluster detection failed
  if (!out.tri_cluster && nsorted >= 2) {
    // Need at least two distinct frequency clusters separated by at least 10% (inclusive).
    if (static_cast<uint64_t>(sorted[nsorted-1].khz - sorted[0].khz) * 10 >=
        static_cast<uint64_t>(sorted[0].khz)) {
      // Lowest-frequency cluster(s) (within 5% of min_khz, inclusive) are efficiency cores;
      // all faster clusters are performance cores.
      long min_khz = sorted[0].khz;
      for (int i = 0; i < nsorted; ++i) {
        bool is_e = static_cast<uint64_t>(sorted[i].khz - min_khz) * 20 <=
                    static_cast<uint64_t>(min_khz);
        if (is_e)
          CPU_OR(&out.e_mask, &out.e_mask, &sorted[i].mask);
        else
          CPU_OR(&out.p_mask, &out.p_mask, &sorted[i].mask);
      }
      out.p_cpus = CPU_COUNT(&out.p_mask);
      out.e_cpus = CPU_COUNT(&out.e_mask);
      out.heterogeneous = true;
    }
  }

  // Validate: check for overlaps and coverage
  if (out.heterogeneous) {
    cpu_set_t seen;
    CPU_ZERO(&seen);
    bool overlap = false;
    for (int i = 0; i < ncpu; ++i) {
      if (CPU_ISSET(i, &out.p_mask) && CPU_ISSET(i, &out.e_mask)) overlap = true;
      if (CPU_ISSET(i, &out.p_mask) || CPU_ISSET(i, &out.e_mask)) {
        if (CPU_ISSET(i, &seen)) overlap = true;
        CPU_SET(i, &seen);
      }
    }
    // Check coverage
    bool all_covered = true;
    for (int i = 0; i < ncpu; ++i) {
      if (!CPU_ISSET(i, &seen)) {
        if (have_online && CPU_ISSET(i, online)) {
          all_covered = false;
          break;
        }
      }
    }
    if (overlap || !all_covered) {
      out.heterogeneous = false;
      out.tri_cluster = false;
      CPU_ZERO(&out.p_mask);
      CPU_ZERO(&out.e_mask);
      CPU_ZERO(&out.prime_mask);
      CPU_ZERO(&out.perf_mask);
      CPU_ZERO(&out.eff_mask);
    }
  }

  return out;
}

inline void init() {
  if (g_initialized) return;
  g_initialized = true;

  int ncpu = static_cast<int>(sysconf(_SC_NPROCESSORS_CONF));
  if (ncpu < 1) ncpu = 1;
  if (ncpu > CPU_SETSIZE) ncpu = CPU_SETSIZE;

  // Read currently online CPUs to tolerate hotplugged-offline cores without narrowing
  // hardware masks to the startup process's Cpus_allowed_list.
  cpu_set_t online_mask;
  CPU_ZERO(&online_mask);
  int online_count = 0;
  if (FILE* f = fopen("/sys/devices/system/cpu/online", "r")) {
    char buf[256];
    size_t n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    buf[n] = '\0';
    parse_cpu_list(buf, &online_mask, &online_count);
  }

  // Read cpufreq policy max frequencies from cpuinfo_max_freq for all policies first;
  // only fall back uniformly to scaling_max_freq if cpuinfo_max_freq is unavailable.
  auto read_policy_khz = [](const char* pol_name, const char* file) -> long {
    char path[320];
    snprintf(path, sizeof path, "/sys/devices/system/cpu/cpufreq/%.63s/%s", pol_name, file);
    long khz = 0;
    if (FILE* f = fopen(path, "r")) {
      if (fscanf(f, "%ld", &khz) != 1) khz = 0;
      fclose(f);
    }
    return khz > 0 ? khz : 0;
  };

  RawPolicy raw[16]{};
  char pol_names[16][64]{};
  int nraw = 0;
  bool all_have_cpuinfo = true;

  DIR* dir = opendir("/sys/devices/system/cpu/cpufreq");
  if (dir) {
    while (dirent* e = readdir(dir)) {
      if (strncmp(e->d_name, "policy", 6) != 0 || nraw >= 16) continue;
      const size_t name_len = strlen(e->d_name);
      if (name_len >= sizeof pol_names[0]) continue;
      char path[320], buf[256];
      snprintf(path, sizeof path, "/sys/devices/system/cpu/cpufreq/%s/related_cpus", e->d_name);
      FILE* f = fopen(path, "r");
      if (!f) {
        snprintf(path, sizeof path, "/sys/devices/system/cpu/cpufreq/%s/affected_cpus", e->d_name);
        f = fopen(path, "r");
      }
      if (!f) continue;
      size_t n = fread(buf, 1, sizeof buf - 1, f);
      fclose(f);
      buf[n] = '\0';

      cpu_set_t parsed;
      CPU_ZERO(&parsed);
      int parsed_count = 0;
      parse_cpu_list(buf, &parsed, &parsed_count);

      RawPolicy& rp = raw[nraw];
      rp.count = clamp_cpu_set(ncpu, parsed, &rp.mask);
      if (rp.count <= 0) continue;

      memcpy(pol_names[nraw], e->d_name, name_len + 1);
      rp.cpuinfo_khz = read_policy_khz(pol_names[nraw], "cpuinfo_max_freq");
      rp.scaling_khz = 0;
      if (rp.cpuinfo_khz <= 0) all_have_cpuinfo = false;
      ++nraw;
    }
    closedir(dir);
  }
  if (!all_have_cpuinfo) {
    for (int i = 0; i < nraw; ++i)
      raw[i].scaling_khz = read_policy_khz(pol_names[i], "scaling_max_freq");
  }

  Policy policies[16]{};
  const int npol = resolve_policy_freqs(ncpu, raw, nraw, policies, 16);

  g_info = classify(ncpu, policies, npol, online_count > 0 ? &online_mask : nullptr);
  if (g_info.tri_cluster) {
    logf("ikernel: cpu_topo: %d CPUs (%d prime, %d perf, %d eff) [tri-cluster]",
         g_info.total, g_info.prime_cpus, g_info.perf_cpus, g_info.eff_cpus);
  } else if (g_info.heterogeneous) {
    logf("ikernel: cpu_topo: %d CPUs (%d P, %d E)", g_info.total, g_info.p_cpus, g_info.e_cpus);
  } else {
    logf("ikernel: cpu_topo: %d CPUs (homogeneous)", g_info.total);
  }
}

inline const Info& info() {
  if (!g_initialized) init();
  return g_info;
}

// Maximum thread parallelism for BSDTHREAD_CTL_QOS_MAX_PARALLELISM (cmd 0x800).
// Matches XNU's bsdthread_get_max_parallelism: qos is THREAD_QOS_* (0 for
// REALTIME, 1..6 otherwise); flags bits are COUNT_LOGICAL (0x1), REALTIME (0x2),
// and CLUSTER_SHARED_RSRC (0x4, unsupported without cluster-shared units).
// Returns >= 1 on success, -1 for EINVAL, or -2 for ENOTSUP.
//
// Dimensity 9400+ optimization: tri-cluster aware parallelism
inline int qos_max_parallelism(const Info& t, uint64_t qos, uint64_t flags) {
  constexpr uint64_t kCountLogical = 0x1;
  constexpr uint64_t kRealtime = 0x2;
  constexpr uint64_t kClusterShared = 0x4;
  if (flags & ~(kCountLogical | kRealtime | kClusterShared)) return -1;
  if (flags & kClusterShared) return -2;
  if (flags & kRealtime) {
    if (qos != 0) return -1;
    // Realtime: use prime + performance cores on tri-cluster
    return t.tri_cluster ? (t.prime_cpus + t.perf_cpus) : (t.heterogeneous ? t.p_cpus : t.total);
  }
  if (qos < 1 || qos > 6) return -1;
  // QoS 1-2 (background): efficiency cores only
  if (t.tri_cluster && qos <= 2) return t.eff_cpus;
  // QoS 3-4 (utility): performance cores
  if (t.tri_cluster && qos <= 4) return t.perf_cpus;
  // QoS 5-6 (user-interactive): all cores
  return t.total;
}

// Commpage cluster count (_COMM_PAGE_CPU_CLUSTERS) and logical CPU -> cluster ID map
// (_COMM_PAGE_CPU_TO_CLUSTER, 256-byte table). Cluster 0 is efficiency cores (or the
// single cluster on homogeneous hosts); cluster 1 is performance cores.
// Dimensity 9400+: cluster 0 = efficiency, cluster 1 = performance, cluster 2 = prime
inline uint8_t cluster_count(const Info& t) {
  return t.tri_cluster ? 3 : (t.heterogeneous ? 2 : 1);
}

inline void fill_cpu_to_cluster(const Info& t, uint8_t* table, size_t len) {
  if (!table || len == 0) return;
  memset(table, 0, len);
  if (!t.heterogeneous) return;
  const size_t total = t.total > 0 ? static_cast<size_t>(t.total) : 0;
  const size_t limit = total < len ? total : len;
  for (size_t c = 0; c < limit && c < static_cast<size_t>(CPU_SETSIZE); ++c) {
    if (t.tri_cluster) {
      // Tri-cluster: 0 = efficiency, 1 = performance, 2 = prime
      if (CPU_ISSET(static_cast<int>(c), &t.prime_mask))
        table[c] = 2;
      else if (CPU_ISSET(static_cast<int>(c), &t.perf_mask))
        table[c] = 1;
      else
        table[c] = 0;
    } else {
      // Bi-cluster: 0 = efficiency, 1 = performance
      table[c] = CPU_ISSET(static_cast<int>(c), &t.p_mask) ? 1 : 0;
    }
  }
}

}  // namespace idroid::cpu_topo
