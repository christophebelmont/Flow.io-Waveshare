import type { Role } from './entities';
import { FIRMWARE_BANDS } from './gauge-model';
export type QualityTone='good'|'watch'|'medium'|'bad'|'outside';
export interface QualityBand {from:number;to:number;tone:QualityTone;label:string;}
export interface GaugeQuality {tone:QualityTone;label:string;rangeLabel:string;bands:QualityBand[];}
function toneAt(role:Role,value:number):QualityTone|undefined {
  const b=role==='ph'||role==='orp'?FIRMWARE_BANDS[role]:undefined;if(!b)return undefined;
  if(value<b.criticalLowEnd||value>b.criticalHighStart)return 'bad';
  if(value<b.warningLowEnd||value>b.warningHighStart)return 'medium';
  return 'good';
}
function labelFor(tone:QualityTone,role:Role):string {
  if(role==='orp')return tone==='good'?'Dans la plage cible':tone==='medium'?'À surveiller':'Hors plage cible';
  return tone==='good'?'Bon':tone==='medium'?'Moyen':'Mauvais';
}
export function qualityFor(role:Role,value:number|undefined,min:number,max:number):GaugeQuality|undefined {
  if(!['ph','orp'].includes(role)||value===undefined||!Number.isFinite(value)||!Number.isFinite(min)||!Number.isFinite(max)||max<=min)return undefined;
  const tone=toneAt(role,value)!;
  const b=FIRMWARE_BANDS[role as 'ph'|'orp']!,boundaries=[min,b.criticalLowEnd,b.warningLowEnd,b.warningHighStart,b.criticalHighStart,max];
  const points=[...new Set(boundaries.filter(point=>Number.isFinite(point)&&point>=min&&point<=max))].sort((a,b)=>a-b),bands:QualityBand[]=[];
  for(let i=0;i<points.length-1;i++){const from=points[i],to=points[i+1];if(to<=from)continue;const bandTone=toneAt(role,(from+to)/2);if(!bandTone)continue;const label=labelFor(bandTone,role),previous=bands[bands.length-1];if(previous&&previous.tone===bandTone&&previous.to===from)previous.to=to;else bands.push({from,to,tone:bandTone,label});}
  const rangeLabel=`Bon : ${b.warningLowEnd}–${b.warningHighStart} · moyen : ${b.criticalLowEnd}–${b.warningLowEnd} et ${b.warningHighStart}–${b.criticalHighStart}`.replace(/\./g,',')+(role==='orp'?' mV':'');
  return {tone,label:labelFor(tone,role),rangeLabel,bands};
}
export function bandPath(from:number,to:number,min:number,max:number,radius=50,startAngle=135,span=270){
  if(![from,to,min,max,radius].every(Number.isFinite)||to<=from||max<=min)return '';
  const a0=Math.min(1,Math.max(0,(from-min)/(max-min))),a1=Math.min(1,Math.max(0,(to-min)/(max-min)));if(a1<=a0)return '';
  const start=startAngle+span*a0,end=startAngle+span*a1,point=(degrees:number)=>{const r=degrees*Math.PI/180;return{x:60+radius*Math.cos(r),y:60+radius*Math.sin(r)};},p0=point(start),p1=point(end);
  return `M ${p0.x.toFixed(3)} ${p0.y.toFixed(3)} A ${radius} ${radius} 0 ${end-start>180?1:0} 1 ${p1.x.toFixed(3)} ${p1.y.toFixed(3)}`;
}

/** Position du repère de valeur sur un arc de 270° (départ à 7 h 30), rayon r dans un repère 120×120. */
export function arcMarker(value:number,min:number,max:number,radius=46,startAngle=135,span=270){const f=Math.min(1,Math.max(0,(value-min)/(max-min))),r=(startAngle+span*f)*Math.PI/180;return{x:60+radius*Math.cos(r),y:60+radius*Math.sin(r)};}

/** Zones du cadran de pression Nextion (bar) : vert, jaune, orange, rouge. */
const PRESSURE_ZONES:Array<{to:number;tone:QualityTone;label:string}>=[{to:1.25,tone:'good',label:'Normale'},{to:1.7,tone:'watch',label:'Élevée'},{to:2.1,tone:'medium',label:'Haute'},{to:Infinity,tone:'bad',label:'Trop haute'}];
export function pressureQuality(value:number|undefined,min:number,max:number):GaugeQuality|undefined{
  if(value===undefined||![value,min,max].every(Number.isFinite)||max<=min)return undefined;
  const bands:QualityBand[]=[];let from=min;
  for(const zone of PRESSURE_ZONES){const to=Math.min(zone.to,max);if(to>from){bands.push({from,to,tone:zone.tone,label:zone.label});from=to;}if(from>=max)break;}
  const zone=PRESSURE_ZONES.find(z=>value<=z.to)!;
  return{tone:zone.tone,label:zone.label,rangeLabel:'Normale : jusqu’à 1,25 bar · élevée : 1,25–1,7 · haute : 1,7–2,1 · trop haute : au-delà',bands};
}
