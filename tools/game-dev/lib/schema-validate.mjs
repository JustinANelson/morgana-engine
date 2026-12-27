// Zero-dependency JSON Schema Draft 2020-12 validator tailored to Morgana's exported docs/schemas/*.schema.json.
// Supports: $ref, $defs, type (scalar or array), enum, const, required, properties,
// additionalProperties (boolean or schema), items, anyOf, oneOf, minimum, maximum, minLength, maxLength.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const DEFAULT_ENGINE_ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..', '..', '..');
const SCHEMA_CACHE = new Map();

function escapePointer(seg) {
  return String(seg).replace(/~/g, '~0').replace(/\//g, '~1');
}

function joinPointer(base, seg) {
  return `${base}/${escapePointer(seg)}`;
}

function resolveRef(root, ref) {
  if (typeof ref !== 'string' || !ref.startsWith('#/')) return null;
  const parts = ref.slice(2).split('/').map((s) => s.replace(/~1/g, '/').replace(/~0/g, '~'));
  let cur = root;
  for (const p of parts) {
    if (!cur || typeof cur !== 'object' || !(p in cur)) return null;
    cur = cur[p];
  }
  return cur;
}

function matchesType(value, expected) {
  switch (expected) {
    case 'null': return value === null;
    case 'boolean': return typeof value === 'boolean';
    case 'integer': return typeof value === 'number' && Number.isInteger(value);
    case 'number': return typeof value === 'number' && Number.isFinite(value);
    case 'string': return typeof value === 'string';
    case 'array': return Array.isArray(value);
    case 'object': return value !== null && typeof value === 'object' && !Array.isArray(value);
    default: return true;
  }
}

function valueTypeName(value) {
  if (value === null) return 'null';
  if (Array.isArray(value)) return 'array';
  return typeof value;
}

function deepEqual(a, b) {
  if (a === b) return true;
  if (typeof a !== typeof b || a === null || b === null) return false;
  if (Array.isArray(a) !== Array.isArray(b)) return false;
  if (Array.isArray(a)) {
    return a.length === b.length && a.every((v, i) => deepEqual(v, b[i]));
  }
  if (typeof a === 'object') {
    const ka = Object.keys(a);
    const kb = Object.keys(b);
    return ka.length === kb.length && ka.every((k) => k in b && deepEqual(a[k], b[k]));
  }
  return false;
}

function validateNode(root, schema, value, pointer, errors, depth = 0) {
  if (!schema || typeof schema !== 'object' || depth > 24) return;

  if (schema.$ref) {
    const target = resolveRef(root, schema.$ref);
    if (target) validateNode(root, target, value, pointer, errors, depth + 1);
    return;
  }

  if (Array.isArray(schema.anyOf)) {
    const matched = schema.anyOf.some((branch) => {
      const sub = [];
      validateNode(root, branch, value, pointer, sub, depth + 1);
      return sub.length === 0;
    });
    if (!matched) {
      errors.push(`${pointer || '/'}: does not match any allowed schema variant`);
    }
    return;
  }

  if (Array.isArray(schema.oneOf)) {
    const discHits = [];
    for (const branch of schema.oneOf) {
      const sub = [];
      validateNode(root, branch, value, pointer, sub, depth + 1);
      if (sub.length === 0) discHits.push(branch);
    }
    if (discHits.length !== 1) {
      if (discHits.length === 0) {
        const discriminatorKey = value && typeof value === 'object' && !Array.isArray(value)
          ? (value._type !== undefined ? '_type' : (value.pkt !== undefined ? 'pkt' : null))
          : null;
        if (discriminatorKey) {
          errors.push(`${pointer || '/'}: invalid ${discriminatorKey} variant "${value[discriminatorKey]}" or invalid fields`);
        } else {
          errors.push(`${pointer || '/'}: does not match any allowed schema variant`);
        }
      } else {
        errors.push(`${pointer || '/'}: matched ${discHits.length} mutually exclusive variants`);
      }
    }
    return;
  }

  if (schema.const !== undefined && !deepEqual(value, schema.const)) {
    errors.push(`${pointer || '/'}: must equal ${JSON.stringify(schema.const)}`);
    return;
  }

  if (Array.isArray(schema.enum) && !schema.enum.some((opt) => deepEqual(value, opt))) {
    errors.push(`${pointer || '/'}: "${String(value)}" must be one of [${schema.enum.join(', ')}]`);
    return;
  }

  if (schema.type !== undefined) {
    const allowed = Array.isArray(schema.type) ? schema.type : [schema.type];
    if (!allowed.some((t) => matchesType(value, t))) {
      errors.push(`${pointer || '/'}: expected ${allowed.join('|')}, got ${valueTypeName(value)}`);
      return;
    }
  }

  if (typeof value === 'string') {
    if (typeof schema.minLength === 'number' && value.length < schema.minLength) {
      errors.push(`${pointer || '/'}: string length ${value.length} < minimum ${schema.minLength}`);
    }
    if (typeof schema.maxLength === 'number' && value.length > schema.maxLength) {
      errors.push(`${pointer || '/'}: string length ${value.length} > maximum ${schema.maxLength}`);
    }
  }

  if (typeof value === 'number') {
    if (typeof schema.minimum === 'number' && value < schema.minimum) {
      errors.push(`${pointer || '/'}: value ${value} < minimum ${schema.minimum}`);
    }
    if (typeof schema.maximum === 'number' && value > schema.maximum) {
      errors.push(`${pointer || '/'}: value ${value} > maximum ${schema.maximum}`);
    }
  }

  if (Array.isArray(value) && schema.items) {
    for (let i = 0; i < value.length; i++) {
      validateNode(root, schema.items, value[i], joinPointer(pointer, i), errors, depth + 1);
    }
  }

  if (value !== null && typeof value === 'object' && !Array.isArray(value)) {
    if (Array.isArray(schema.required)) {
      for (const reqKey of schema.required) {
        if (!(reqKey in value) || value[reqKey] === undefined) {
          errors.push(`${joinPointer(pointer, reqKey)}: required field is missing`);
        }
      }
    }
    const props = schema.properties && typeof schema.properties === 'object' ? schema.properties : {};
    for (const [k, v] of Object.entries(value)) {
      if (k in props) {
        validateNode(root, props[k], v, joinPointer(pointer, k), errors, depth + 1);
      } else if (schema.additionalProperties === false) {
        errors.push(`${joinPointer(pointer, k)}: unknown property`);
      } else if (schema.additionalProperties && typeof schema.additionalProperties === 'object') {
        validateNode(root, schema.additionalProperties, v, joinPointer(pointer, k), errors, depth + 1);
      }
    }
  }
}

/**
 * Validates `doc` against a JSON Schema object.
 * Returns an array of RFC 6901 pointer error strings (empty when valid).
 */
export function validateAgainstSchema(doc, schema) {
  const errors = [];
  validateNode(schema, schema, doc, '', errors, 0);
  return errors;
}

/**
 * Loads and caches `<engineRoot>/docs/schemas/<key>.schema.json`.
 * Returns null if the schema file does not exist (e.g. standalone install without docs/schemas).
 */
export function loadEngineSchema(key, engineRoot = DEFAULT_ENGINE_ROOT) {
  const normalized = key === 'game.json' ? 'game' : String(key || '').trim();
  if (!normalized) return null;
  const cacheKey = `${path.resolve(engineRoot)}::${normalized}`;
  if (SCHEMA_CACHE.has(cacheKey)) return SCHEMA_CACHE.get(cacheKey);
  const schemaPath = path.join(engineRoot, 'docs', 'schemas', `${normalized}.schema.json`);
  if (!fs.existsSync(schemaPath)) {
    SCHEMA_CACHE.set(cacheKey, null);
    return null;
  }
  try {
    const parsed = JSON.parse(fs.readFileSync(schemaPath, 'utf8'));
    SCHEMA_CACHE.set(cacheKey, parsed);
    return parsed;
  } catch {
    SCHEMA_CACHE.set(cacheKey, null);
    return null;
  }
}

export function clearSchemaCache() {
  SCHEMA_CACHE.clear();
}
