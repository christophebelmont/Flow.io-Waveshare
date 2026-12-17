import { MEASUREMENTS,type Measurement } from './entities';
export type VisualType='tile'|'arc'|'needle';export interface Scale{type:VisualType;min:number;max:number;}export type Visuals=Record<Measurement,Scale>;
/** Échelles d'affichage du firmware (Value.h : défauts du registre) ; pression : bar, plage de service du capteur. */
export const FIRMWARE_SCALES:Record<Measurement,{min:number;max:number}>={water_temperature:{min:0,max:40},air_temperature:{min:-10,max:45},ph:{min:6.4,max:8.4},orp:{min:350,max:900},pressure:{min:0,max:1.8}};
/** Zones de couleur du firmware (runtimeui.json) : critique bas < avertissement bas < bon < avertissement haut < critique haut. */
export const FIRMWARE_BANDS:Partial<Record<Measurement,{criticalLowEnd:number;warningLowEnd:number;warningHighStart:number;criticalHighStart:number}>>={ph:{criticalLowEnd:6.8,warningLowEnd:7,warningHighStart:7.6,criticalHighStart:7.8},orp:{criticalLowEnd:500,warningLowEnd:620,warningHighStart:760,criticalHighStart:820}};
const DEFAULTS:Visuals={water_temperature:{type:'tile',...FIRMWARE_SCALES.water_temperature},air_temperature:{type:'tile',...FIRMWARE_SCALES.air_temperature},ph:{type:'arc',...FIRMWARE_SCALES.ph},orp:{type:'arc',...FIRMWARE_SCALES.orp},pressure:{type:'needle',...FIRMWARE_SCALES.pressure}};
/** Rôle de mesure d'une entité Flow.io d'après son suffixe firmware (unique_id ou entity_id). */
export function measurementOf(id:string):Measurement|undefined{const m=/(?:^|[._])(io_wat_tmp|io_air_tmp|io_ph|io_orp|io_psi)(?:_\d+)?$/.exec(id);return m?({io_wat_tmp:'water_temperature',io_air_tmp:'air_temperature',io_ph:'ph',io_orp:'orp',io_psi:'pressure'} as const)[m[1] as 'io_ph']:undefined;}
/** Échelle d'une mesure : attributs min/max de l'entité s'ils existent, sinon l'échelle du firmware pour les 5 mesures connues. */
export function scaleFor(id:string,attributes?:Record<string,unknown>):{min:number;max:number}|undefined{const role=measurementOf(id);return attributeScale(attributes)??(role?FIRMWARE_SCALES[role]:undefined);}
const LEGACY_MAX:Partial<Record<Measurement,number[]>>={ph:[14],orp:[1000],pressure:[3,19]};
const LEGACY_RANGES:Partial<Record<Measurement,Array<[number,number]>>>={ph:[[6,8.4]],orp:[[400,1000]],pressure:[[0.15,1.8],[0,2.5]],air_temperature:[[-10,50]]};
export function normalizeVisuals(input:unknown):Visuals{
if(input!==undefined&&(!input||typeof input!=='object'||Array.isArray(input)))throw new Error('visuals doit être un objet');
const raw=(input??{}) as Record<string,unknown>,result={} as Visuals;
for(const key of Object.keys(raw))if(!(MEASUREMENTS as readonly string[]).includes(key))throw new Error('Mesure visuelle inconnue');
for(const role of MEASUREMENTS){
const value=raw[role];if(value!==undefined&&(!value||typeof value!=='object'||Array.isArray(value)))throw new Error('Échelle invalide');
const v=(value??{}) as Record<string,unknown>,d=DEFAULTS[role],type=v.type??d.type,min=v.min??d.min,max=v.max??d.max;
if(typeof type!=='string'||!['tile','arc','needle'].includes(type)||typeof min!=='number'||typeof max!=='number'||![min,max,max-min].every(Number.isFinite)||max<=min)throw new Error('Échelle finie attendue avec max supérieur à min');
const scale:Scale={type:type as VisualType,min,max};
if(scale.min===0&&LEGACY_MAX[role]?.includes(scale.max)||LEGACY_RANGES[role]?.some(([a,b])=>a===scale.min&&b===scale.max)){scale.min=d.min;scale.max=d.max;}
result[role]=scale;
}return result;
}
export function numericValue(value:unknown):number|undefined{if(typeof value!=='number'&&typeof value!=='string')return undefined;if(typeof value==='string'&&!value.trim())return undefined;const n=Number(value);return Number.isFinite(n)?n:undefined;}
export function attributeScale(attributes?:Record<string,unknown>):{min:number;max:number}|undefined{const min=numericValue(attributes?.min),max=numericValue(attributes?.max);return min!==undefined&&max!==undefined&&max>min?{min,max}:undefined;}
export function gaugeGeometry(value:number|undefined,min:number,max:number,setpoint?:number,ring=false){if(value===undefined||![value,min,max,max-min].every(Number.isFinite)||max<=min)return undefined;const raw=(value-min)/(max-min),ratio=Math.min(1,Math.max(0,raw)),sweep=ring?360:270,start=ring?-90:135,circumference=2*Math.PI*50,arc=circumference*sweep/360;const point=(fraction:number,radius:number)=>{const a=(start+sweep*fraction)*Math.PI/180;return{x:60+radius*Math.cos(a),y:60+radius*Math.sin(a)};};return{ratio,arc,circumference,progress:arc*ratio,start,outOfRange:raw<0||raw>1,needleStart:point(ratio,35),needleEnd:point(ratio,52),target:setpoint!==undefined&&Number.isFinite(setpoint)&&setpoint>=min&&setpoint<=max?point((setpoint-min)/(max-min),46):undefined};}

/** Échelle effective : réglage de l'utilisateur (différent du défaut firmware) > attributs min/max de l'entité > défaut firmware. */
export function effectiveScale(role:Measurement,configured:{min:number;max:number}|undefined,attributes?:Record<string,unknown>):{min:number;max:number}{const d=FIRMWARE_SCALES[role];if(configured&&(configured.min!==d.min||configured.max!==d.max))return configured;return attributeScale(attributes)??d;}

/** Échelle d'une jauge avec minimum/maximum éventuellement fixés par l'utilisateur (l'autre borne reste celle de l'entité ou du firmware). */
export function userScale(role:Measurement,user:{min?:number;max?:number}|undefined,attributes?:Record<string,unknown>):{min:number;max:number}{const base=attributeScale(attributes)??FIRMWARE_SCALES[role],min=user?.min??base.min,max=user?.max??base.max;return max>min?{min,max}:base;}
