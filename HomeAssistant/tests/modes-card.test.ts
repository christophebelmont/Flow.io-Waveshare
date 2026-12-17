import{it,expect}from'vitest';
import{modeChoices,normalizeModesConfig}from'../src/modes-card-model';
it('ne propose que Auto, Manuel et Hiver dans cet ordre',()=>{expect(modeChoices(['Hiver','Auto','Manu','Autre'])).toEqual(['Auto','Manu','Hiver']);});
it('configuration par défaut',()=>{const c=normalizeModesConfig({type:'custom:flowio-modes-card'});expect(c.title).toBe('Mode de fonctionnement');expect(c.design).toBe('flowio');});
