/** Simule la détection du registre HA : l'instance est fixée après normalisation (flowio par défaut). */
export function withInstance<A extends unknown[], R extends { instance: string }>(
  normalize: (input: unknown, ...rest: A) => R
) {
  return (input: unknown, ...rest: A): R => {
    const raw = input && typeof input === 'object' && !Array.isArray(input) ? { ...(input as Record<string, unknown>) } : input;
    let instance = 'flowio';
    if (raw && typeof raw === 'object' && 'instance' in raw) {
      const value = (raw as Record<string, unknown>).instance;
      if (typeof value !== 'string' || (value.trim() && !/^[a-z0-9]+(?:_[a-z0-9]+)*$/.test(value.trim().toLowerCase().replace(/_+$/, '')))) throw new Error('Instance invalide');
      instance = value.trim().toLowerCase().replace(/_+$/, '');
      delete (raw as Record<string, unknown>).instance;
    }
    return { ...normalize(raw, ...rest), instance };
  };
}
