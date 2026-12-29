export const mb = (kb) => `${(kb / 1024).toFixed(1)} MB`;

export const STATES = {
  R: "Running",
  S: "Sleeping",
  D: "Disk wait",
  T: "Stopped",
  t: "Traced",
  Z: "Zombie",
  I: "Idle",
  X: "Dead",
};
